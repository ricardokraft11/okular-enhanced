# Side Quest: subset/embedding de fontes para edição inline no Editar PDF

> Side quest do `PDF_EDITING_DEVELOPMENT_PLAN.md` v2. Não é uma fase do plano principal — é um subprojeto paralelo que **estende a Trilha A.2** (edição de texto importado em qualquer fonte) e destrava parte da Trilha B (reflow) com um pipeline próprio de fontes.

## Por que existe esta side quest

O plano principal v2 organiza a evolução do `Editar PDF` em trilhas paralelas de capacidade (0/A-J), não em fases sequenciais. A Trilha A cobre edição de objetos; a Trilha B cobre reflow; a Trilha F cobre redaction; a Trilha 0 sustenta qualidade, fixtures, render diff e contrato de protocolo. Cada trilha mantém o invariante "o conteúdo original do PDF não muda na semântica de bytes além do estritamente necessário".

A capacidade de **editar inline o texto importado preservando a fonte original** é ortogonal ao resto da Trilha A: depende de tooling de fontes (subsetting, ToUnicode, embedding rights, fontconfig matching, shaping) que cresce em si mesmo até virar um subprojeto. Forçar isso dentro de uma entrega genérica de "objetos" sobrecarrega a trilha e mistura preocupações. Forçar a esperar reflow adia indefinidamente um ganho concreto de UX (fechar a distância para Foxit/Acrobat em texto não-Base14).

A solução: tratar o pipeline de fontes como SQ1, com fases internas próprias (A/B/C/D), critérios de aceite próprios e releases independentes. Cada fase desta side quest é mergeável quando estiver pronta; as trilhas do plano principal continuam progredindo em paralelo.

## Posição no roadmap

| Plano v2 | Estado | O que entrega |
|---|---|---|
| Trilha A.1 | concluída | texto/forma simples, move nativo de texto via `Tm`, delete seguro e fallback visual universal |
| Trilha A.2 / SQ1 | proposto, plano completo | edição inline de texto importado em qualquer fonte; texto continua selecionável após edição |
| Trilha A.3-A.4 | proposto | imagens originais e gráficos vetoriais |
| Trilha B / SQ2 | proposto, plano a criar | reflow real de parágrafos com Knuth-Plass + HarfBuzz |
| Trilha F / SQ3 | proposto, plano a criar | redaction sanitizante real |

A side quest assume como pré-condição a Trilha A.1 já entregue e o contrato atual de importação de objetos originais. Não bloqueia Trilha C-J, mas é pré-requisito prático para Trilha B.

## Compromisso de qualidade

Este plano não aceita atalhos. Ele descreve o que é necessário para uma implementação **comparável a Foxit/Acrobat** em fonte handling — não uma versão "talvez funcione". As 4 fases são todas para entregar; a divisão é só para mergear valor incrementalmente, não para decidir parar antes do fim.

## Origem

Versão revisada do plano original em `~/Documentos/plano_detalhado_de_implementação_para_criar_um_pipeline_de_subset_embedding_de_fontes_com_o_uso_de_FontTools.txt`. Reorganiza o trabalho em fases independentemente entregáveis, define contratos precisos entre helper Python e modelo C++, e explicita armadilhas que o plano original tratava como "passos" simples.

## Audiência e propósito

Este documento é destinado a **agentes de IA** (Claude Code, Hermes, Codex) que vão estudá-lo e implementá-lo. Por isso:

- Cada fase tem critérios de aceite mensuráveis e comandos de validação executáveis.
- Toda decisão arquitetural inclui o "porquê", para que um agente futuro entenda o que pode e o que **não pode** mexer.
- Caminhos de arquivo são absolutos quando se referem ao runtime do sistema, e relativos a `~/okular/` quando se referem ao fork.
- Termos PDF (operadores, dicionários, tabelas) usam o vocabulário da PDF 1.7 spec (ISO 32000-1) — ver glossário no fim.

## Estado de partida (referência fixa)

Antes de começar qualquer fase, leia e confirme:

1. `~/okular/OKULAR_AI_TRANSLATION_CHANGELOG.md`, entradas de 2026-05-08 (top do arquivo) — descrevem o estado do `Editar PDF` neste momento.
2. `~/okular/tools/okular-pdf-edit` — helper Python autossuficiente; é o único componente que mexe em bytes do PDF.
3. `~/okular/part/pdfeditmodel.{h,cpp}` — modelo C++ que serializa operações para o helper.
4. `~/okular/part/pageview.cpp` — UI; renderiza overlays e dispara salvamentos.
5. `~/okular/autotests/pdfeditmodeltest.cpp` e `~/okular/tools/test_okular_pdf_edit.py` — suites obrigatórias antes/depois de qualquer mudança.

**Funções/predicados existentes que este plano usa como contrato:**

- Helper Python:
  - `validate_original_text_edit(page, instructions, operation)` — atualmente trata `editOriginalText` (re-encoding), `delete=true`, `move=true` e `nativeMoveOnly=true`.
  - `apply_original_edits(pdf, text_operations, shape_operations, delete_operations)` — pipeline de batch.
  - `inspect_text_editability(page, font, operator, operands)` — gate para Base14.
  - `inspect_page(pdf, page_number, ocr_fallback, refine_with_pymupdf)` — fonte de verdade dos objetos importados.
- Modelo C++:
  - `PdfEditItem::hasPendingImportedTextEdit()` (text+text-edit), `hasPendingImportedNativeMove()` (text+move-only), `hasPendingImportedVisualMove()` (fallback raster).
  - `PdfEditItem::editableImportedText`, `groupedText`, `streamOperationIndexes`, `fontResource`, `fontBaseName`, `encodedText`.

**Capacidades já em produção:**

- **Mover** texto importado (single ou agrupado, qualquer fonte) preservando texto selecionável: já funciona via `nativeMoveOnly`. Este plano **não duplica** esse caminho; apenas o estende.
- **Editar texto Base14 simples**: já funciona via `editOriginalText` com re-encoding Latin-1.
- **Converter para overlay**: já permite reescrever texto em fonte segura embutida pelo overlay.

**Capacidade que este plano adiciona:**

- **Editar inline** (mudar caracteres) o texto importado **mantendo a fonte original embutida**, em PDFs reais com fontes não-Base14. Sem isso, um trecho em fonte Charter, Source Serif, ou CJK tem que ser convertido para overlay (mudando de fonte) ou cair no whiteout+imagem. Com isso, a fonte original continua, e o subset embutido cresce só nos glifos novos.

## Princípios de design não-negociáveis

Cada princípio nasce de uma armadilha que o plano original ignorava.

### P1. Cada fase entrega valor isolada

Razão: meses sem release inviabilizam o projeto. Cada fase é mergeável e instalável; faz sentido até em isolamento.

### P2. O fallback visual existente nunca regride

Razão: hoje o whiteout+imagem é a rede de segurança. Cada fase deve, ao falhar, cair no fallback **com mensagem específica**, não silenciosamente.

### P3. O helper continua modificando o PDF in-place

Razão: substituir páginas por importação de PDF temporário (como o plano original sugeria) quebra cross-references, formulários, links e bookmarks. **Não fazer.** Em vez disso, o helper adiciona objetos novos (FontFile, FontDescriptor, Font) ao `/Resources` da página e reescreve apenas o range de operadores afetado.

### P4. Subset/embedding é caro: cache obrigatório

Razão: subset de Noto Sans CJK leva 1-2 segundos. Sem cache, save de PDF com 10 edições leva 20s. Cache é parte do entregável, não otimização posterior.

### P5. Toda decisão de fonte é determinística e logada

Razão: AI agents vão depurar PDFs em que algum subset deu errado. O log precisa dizer **exatamente** qual fonte foi escolhida, com qual checksum, de onde, e por quê.

### P6. Operação atomicamente cancelável

Razão: se o helper começou a mexer e falhou no meio, o PDF não pode ficar inconsistente. Toda escrita é em arquivo temporário; só rename se completar.

### P7. Limite duro: nunca processar fonte cujo `OS/2.fsType` proíba

Razão: licenciamento. Bits relevantes: `0x0002` (Restricted License), `0x0008` (No Subsetting), `0x0200` (Bitmap Embedding only). Qualquer um destes ⇒ fallback visual ou conversão para overlay.

### P8. PDFs com fonte criptografada/protegida vão pro fallback

Razão: `pikepdf.open` aceita PDFs com `/Encrypt`, mas reescrever stream em PDF cifrado pode invalidar a assinatura. Detectar e abortar para esses.

## Estrutura final (após Fase D)

```
tools/okular-pdf-edit                          # principal helper, hoje monolítico
tools/okular_pdf_edit_pkg/                     # PROPOSTO: pacote Python interno
    __init__.py
    inspect.py                                 # extrai inspect_page e refinement
    apply.py                                   # extrai apply_operations
    fonts/
        __init__.py
        embedding_rights.py                    # OS/2 fsType + decisão
        extract.py                             # ler FontFile do PDF
        match.py                               # fontconfig matching (Fase B)
        subset.py                              # fontTools.subset wrapper
        tounicode.py                           # CMap geração
        encode.py                              # Unicode → bytes para o stream
        cache.py                               # cache em ~/.cache/okular-pdf-edit/fonts/
        shaping.py                             # uharfbuzz wrapper (Fase C)
        cid.py                                 # CIDFont specifics (Fase C)
part/pdfeditmodel.h / .cpp                     # adicionar campos de fonte
part/pageview.cpp                              # gating UI (botão Editar texto habilitado quando subset disponível)
autotests/pdfeditmodeltest.cpp
autotests/pdfeditfontingesttest.cpp            # NOVO em Fase A
tools/test_okular_pdf_edit.py
tools/test_font_subset_embedding.py            # NOVO em Fase A
fixtures/fonts/                                # fontes de teste com OFL/Apache
    NotoSans-Regular-subset-stub.ttf
    SourceSerifPro-Regular.otf
    NotoSansCJK-Regular.subset-cjk.otf
    Charter-NoSubsetting.ttf                   # com fsType 0x0008 para teste de licença
fixtures/pdfs/
    weasyprint-charter-paragraph.pdf
    latex-cmr10-formula.pdf
    word-times-cidfont.pdf
    cjk-noto-paragraph.pdf
    arabic-amiri-paragraph.pdf
```

A migração de `okular-pdf-edit` monolítico para pacote é parte da Fase A — sem ela, helper passa de ~2400 linhas para ~3500+ e fica intratável.

---

## Fase A — Re-subset preservando glyph-set existente

**Status (2026-05-09): concluída no fork local.** Entregue como primeiro corte testável, com fixtures sintéticas TrueType simples em `tools/test_font_subset_embedding.py`, campos de inspeção no helper, dispatch C++ em `PdfEditModel` e operação helper `editOriginalTextRebake`. A implementação cobre fontes simples TrueType embutidas (`/FontFile2`, `/Encoding /WinAnsiEncoding`) quando todos os caracteres do texto novo já existem no cmap do subset original. Type0/CIDFont, glifos novos via fontconfig e scripts com shaping continuam fora desta fase.

**Objetivo:** permitir reordenar/excluir caracteres dentro de um trecho de texto importado em qualquer fonte, **desde que todos os caracteres do novo texto já existam no subset embutido**. Não tenta adicionar glifos novos (deixado para Fase B).

**Cenário coberto:** usuário seleciona "trapaceiro astuto" (em fonte Charter) e quer mudar para "astuto trapaceiro". Os 17 glifos resultantes são um rearranjo dos 17 originais — todos disponíveis. Subset re-emitido contém os mesmos glifos; content stream reescrito com nova sequência.

**Cenário NÃO coberto:** mudar para "astuto malandro" (caracteres `m` e `d` podem não existir no subset original). Esses casos caem no fallback visual ou na sugestão "Converter para overlay" (já existente).

### A.1 Migração estrutural

Mover `~/okular/tools/okular-pdf-edit` para `~/okular/tools/okular_pdf_edit_pkg/__init__.py` + módulos. O script entrypoint vira ~30 linhas:

```python
#!/usr/bin/python3.14
import sys
from okular_pdf_edit_pkg.cli import main
raise SystemExit(main(sys.argv[1:]))
```

**Critério de aceite A.1:**
- `python -m py_compile tools/okular_pdf_edit_pkg/*.py`: OK
- `python tools/test_okular_pdf_edit.py`: 47/47 OK (sem regressão)
- `~/.local/bin/okular-pdf-edit inspect-page <pdf> --page 1`: produz JSON idêntico ao anterior (diff binário aceitável só em campos de versionamento).

### A.2 Detecção de embedability

Novo módulo `okular_pdf_edit_pkg/fonts/embedding_rights.py`:

```python
from dataclasses import dataclass
from enum import Enum
from fontTools.ttLib import TTFont

class EmbeddingPolicy(Enum):
    INSTALLABLE = "installable"     # fsType bits: nenhum
    EDITABLE = "editable"            # 0x0008 set, 0x0002 unset
    PRINT_PREVIEW = "preview"        # 0x0004 set
    RESTRICTED = "restricted"        # 0x0002 set
    NO_SUBSET = "no_subset"          # 0x0100 set
    BITMAP_ONLY = "bitmap_only"      # 0x0200 set

@dataclass(frozen=True)
class EmbeddingDecision:
    policy: EmbeddingPolicy
    can_subset: bool
    can_edit: bool
    reason: str
    fs_type_raw: int

def evaluate_embedding(font_path_or_stream) -> EmbeddingDecision:
    """Lê OS/2.fsType e devolve decisão. Nunca raise — em caso de fonte
    sem tabela OS/2 (raro mas existe), devolve política conservadora
    EDITABLE+can_edit=False com reason explicando."""
    ...
```

Política:
- `RESTRICTED` ou `NO_SUBSET` ou `BITMAP_ONLY` ⇒ `can_subset=False`, `can_edit=False`. Helper aborta o caminho subset e cai no fallback visual.
- `PRINT_PREVIEW` ⇒ `can_subset=True`, `can_edit=False` (não permite alteração de glifos; edição só preserva os existentes — a Fase A inteira está nesse limite, então OK).
- `EDITABLE` ⇒ `can_subset=True`, `can_edit=True` (Fase B).
- `INSTALLABLE` ⇒ `can_subset=True`, `can_edit=True`.

**Critério de aceite A.2:**
- Test fixture `Charter-NoSubsetting.ttf` (criar com fonttools setando fsType=0x0008) → política `NO_SUBSET`, `can_subset=False`.
- Fontes Latin Modern, Source Serif, IBM Plex (todas OFL/Apache) → política `INSTALLABLE`, `can_subset=True`.

### A.3 Extração da fonte embutida do PDF

Novo módulo `okular_pdf_edit_pkg/fonts/extract.py`:

```python
@dataclass
class EmbeddedFontRef:
    font_dict: pikepdf.Dictionary       # objeto /Font no PDF
    descriptor: pikepdf.Dictionary       # /FontDescriptor
    file_stream: pikepdf.Stream          # /FontFile, /FontFile2 ou /FontFile3
    file_subtype: str                    # "Type1", "TrueType", "OpenType", "Type1C", "CIDFontType0C"
    base_name: str                       # ex: "ABCDEF+CharterBT-Roman" (com prefixo de subset)
    raw_base_name: str                   # ex: "CharterBT-Roman" (sem prefixo)
    has_subset_prefix: bool
    is_cidfont: bool
    descendant: pikepdf.Dictionary | None  # se Type0/CID

def find_embedded_font(page, font_resource_name: str) -> EmbeddedFontRef:
    """Localiza /Font no /Resources/Font da página pelo nome (ex: '/F1').
    Resolve Type0 → CIDFont descendente. Lança LookupError se ausente."""

def read_font_bytes(ref: EmbeddedFontRef) -> bytes:
    """Lê stream /FontFile* descomprimido. Para CFF dentro de OpenType,
    devolve o blob CFF cru."""

def load_with_fonttools(ref: EmbeddedFontRef) -> TTFont:
    """Constrói TTFont em memória. Para Type1/CFF puros usa ttx adapter.
    Lança ValueError se a fonte estiver corrompida (verificar checksum
    da tabela head)."""
```

Cuidados:
- /FontFile (Type1) é raro hoje; aceitar mas marcar `editable=False` (Type1 não suporta GSUB/GPOS, e Fase A não precisa deles, mas o pipeline de embedding Type1 é diferente).
- /FontFile3 com /Subtype /OpenType: blob é CFF. fontTools lê com `TTFont(io.BytesIO(blob))`.
- /FontFile3 com /Subtype /Type1C: idem.
- /FontFile2: TrueType direto.

**Critério de aceite A.3:**
- Para cada fixture PDF, `find_embedded_font(page, '/F1')` retorna `EmbeddedFontRef` válido.
- `load_with_fonttools` produz TTFont onde `font['cmap']` decodifica os codepoints visíveis no documento.

### A.4 Re-subset preservando glyph-set

Novo módulo `okular_pdf_edit_pkg/fonts/subset.py`:

```python
@dataclass
class SubsetResult:
    font_bytes: bytes                  # nova fonte serializada (TTF ou CFF wrapped)
    glyph_count: int
    unicodes_present: frozenset[int]
    new_postscript_name: str           # com prefixo de 6 letras gerado
    metrics: SubsetMetrics             # ascent, descent, italic_angle, etc.
    is_cidfont: bool
    output_subtype: str                # "TrueType", "OpenType-CFF", "Type1C"

def resubset_existing_glyphs(
    ref: EmbeddedFontRef,
    decision: EmbeddingDecision,
    extra_unicodes: frozenset[int] = frozenset(),
) -> SubsetResult:
    """Re-emite a fonte mantendo o glyph-set atual mais quaisquer
    `extra_unicodes` que estejam no cmap original. Não busca fontes
    no sistema. Falha com `MissingGlyphsError(missing=set)` se algum
    extra_unicode não estiver no cmap do font original — caller decide
    cair no fallback ou (Fase B) tentar fontconfig."""
```

Configuração `fontTools.subset.Options`:

```python
opts = Options()
opts.layout_features = ['*']                  # preservar GSUB/GPOS
opts.notdef_outline = True
opts.recalc_bounds = True
opts.recalc_timestamp = False                 # determinístico
opts.canonical_order = True
opts.drop_tables += ['DSIG', 'FFTM']          # remover tabelas inúteis
opts.hinting = True                            # PRESERVAR hinting; default removeria
opts.desubroutinize = False                    # mais lento mas mais compatível com Poppler
opts.name_IDs = ['*']
opts.name_legacy = True
opts.name_languages = ['*']
opts.glyph_names = True                        # mantém glyph names no CFF
```

Por que cada um:
- `hinting=True`: a omissão é o erro #1 do plano original. Sem hinting, fontes pequenas borram.
- `desubroutinize=False`: Poppler 24.x ainda tem bugs com CFF subroutinizado mal; o oposto (forçar `True`) era a recomendação antiga. Validar com test fixture antes de mudar.
- `recalc_timestamp=False`: cache vira inválido se timestamp varia.

Geração do prefixo de 6 letras:
```python
def _generate_subset_prefix(font_bytes: bytes, unicodes: frozenset[int]) -> str:
    digest = hashlib.sha256(font_bytes + bytes(sorted(unicodes))).digest()
    alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    return "".join(alphabet[byte % 26] for byte in digest[:6])
```

Determinístico ⇒ mesma fonte+glyph-set produz mesmo prefixo. Ajuda cache (P4) e debugging (P5).

**Critério de aceite A.4:**
- `resubset_existing_glyphs` em fixture `weasyprint-charter-paragraph.pdf` produz subset com mesmo conjunto de unicodes original e PostScript name `XXXXXX+CharterBT-Roman` (6 letras determinísticas).
- `pdffonts -e <pdf-resultante>` detecta a fonte como `embedded subset`.

### A.5 ToUnicode CMap

Novo módulo `okular_pdf_edit_pkg/fonts/tounicode.py`:

```python
def build_tounicode_cmap(
    glyph_to_unicode: dict[int, tuple[int, ...]],
    is_cidfont: bool,
) -> bytes:
    """Gera bytes de uma stream /ToUnicode válida para o subset.
    glyph_to_unicode mapeia GID (TrueType) ou CID (CIDFont) para a
    sequência Unicode resultante (tuple para suportar ligaturas, ex.
    'fi' = (0x66, 0x69))."""
```

Estrutura de saída (PDF spec 9.10.3):

```
/CIDInit /ProcSet findresource begin
12 dict begin
begincmap
/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def
/CMapName /Adobe-Identity-UCS def
/CMapType 2 def
1 begincodespacerange
<0000> <FFFF>
endcodespacerange
N beginbfchar
<0001> <0048>
<0002> <0065>
...
endbfchar
endcmap
CMapName currentdict /CMap defineresource pop
end
end
```

Para sequências (ligatura `<003E>` → "fi"):

```
<003E> <00660069>
```

Para ranges contíguos, usar `bfrange` em vez de `bfchar` (mais compacto):

```
3 beginbfrange
<0001> <000A> <0041>      % maps GIDs 1..10 to U+0041..U+004A
endbfrange
```

**Critério de aceite A.5:**
- Para um subset extraído da fixture, regerar ToUnicode e validar com `qpdf --check` (deve passar) e com `pdftotext`: o texto extraído deve bater com o original.

### A.6 Cache

Novo módulo `okular_pdf_edit_pkg/fonts/cache.py`:

```python
CACHE_ROOT = Path(os.environ.get("XDG_CACHE_HOME", "~/.cache")).expanduser() / "okular-pdf-edit" / "fonts"

@dataclass(frozen=True)
class CacheKey:
    font_sha256: str           # sha256 do FontFile original (lido cru)
    unicodes_sha256: str       # sha256 dos codepoints sorted
    fonttools_version: str     # libs.fontTools.__version__
    schema_version: int        # bump quando mudar opts de subsetting

def cache_key_for(ref: EmbeddedFontRef, unicodes: frozenset[int]) -> CacheKey: ...

def load_or_compute(key: CacheKey, compute: Callable[[], SubsetResult]) -> SubsetResult: ...
```

Layout em disco:
```
~/.cache/okular-pdf-edit/fonts/
    <font_sha256[:2]>/
        <font_sha256>/
            <unicodes_sha256>.subset.bin     # SubsetResult serializado (msgpack)
            <unicodes_sha256>.subset.font    # raw font_bytes
```

Política:
- Tamanho máximo do cache: 256 MB (configurável via env `OKULAR_PDF_EDIT_FONT_CACHE_MAX`).
- LRU pelo `mtime` do `.subset.bin`.
- Limpeza automática quando passa de 90% do limite.

**Critério de aceite A.6:**
- Primeira chamada de `resubset_existing_glyphs` em fixture grande (Noto Sans CJK): mede tempo > 200ms.
- Segunda chamada (mesmo input): tempo < 50ms.
- `XDG_CACHE_HOME=/tmp/test-cache` redireciona para a pasta certa.

### A.7 Inserção dos novos objetos no PDF

Novo módulo `okular_pdf_edit_pkg/fonts/install.py`:

```python
@dataclass
class InstalledFont:
    new_resource_name: pikepdf.Name   # ex: pikepdf.Name("/FEdit_Subset_001")
    font_dict: pikepdf.Dictionary     # já adicionada ao /Resources/Font
    encoding_strategy: EncodingStrategy

def install_subset_into_page(
    pdf: pikepdf.Pdf,
    page: pikepdf.Page,
    original_ref: EmbeddedFontRef,
    subset: SubsetResult,
) -> InstalledFont:
    """Adiciona ao /Resources/Font da página um novo /Font apontando
    para o subset. O nome de recurso é único na página (chamador deve
    consultar resources existentes para evitar colisão).
    Não toca em /Font[<original_resource_name>]: original fica intacto
    para outras partes do PDF que ainda referenciem."""
```

Estrutura criada:

```
/Font/<NovoNome> <<
    /Type /Font
    /Subtype /TrueType                        % ou /Type0 para CIDFont
    /BaseFont /XXXXXX+OriginalName
    /FirstChar ...
    /LastChar ...
    /Widths [...]
    /FontDescriptor <<
        /Type /FontDescriptor
        /FontName /XXXXXX+OriginalName
        /Flags ...
        /FontBBox [...]
        /ItalicAngle ...
        /Ascent ...
        /Descent ...
        /CapHeight ...
        /StemV ...
        /FontFile2 <stream com novo subset>   % ou /FontFile3 para CFF
    >>
    /ToUnicode <stream construída por A.5>
    /Encoding /WinAnsiEncoding                % para Fase A simple-font; CIDFont em Fase C
>>
```

Para CIDFont (Type0) — Fase A toca apenas se a fonte do trecho editado for Type0; senão pula. Em Fase A, decisão conservadora: **se Type0, cai no fallback visual com mensagem `cidfont-unsupported-in-phase-a`**. Type0 fica para Fase C.

**Critério de aceite A.7:**
- PDF resultante passa em `qpdf --check` sem warnings críticos (warnings sobre /Length em streams sintetizados são aceitáveis).
- `pdffonts -e` lista a fonte original E o subset novo (duas linhas), ambas como `embedded`.
- O arquivo cresce em ~tamanho do subset (validar com fixture: subset Charter de 100 glifos ≈ 30-50 KB).

### A.8 Reescrita do content stream

Em `apply.py`, novo handler `editOriginalTextNativeRebake`:

```python
def validate_native_text_rebake(page, instructions, operation, installed_font):
    """Substitui um range [start_idx..end_idx] do stream da página por:
        BT
            <preserved state ops>
            <new_resource_name> <fontSize> Tf
            <new_text_matrix> Tm
            <encoded_glyph_bytes> Tj
        ET
    onde encoded_glyph_bytes vem de A.9."""
```

O range a substituir cobre desde o `BT` mais próximo (incluído) até o `ET` mais próximo (incluído) que envolvem todos os `streamOperationIndexes` afetados. Se vários blocos BT/ET são tocados, falha (Fase A só edita um BT-ET por chamada; multi-bloco fica para Fase D).

Preserva: `cm` (CTM), `q`/`Q`, `gs` (ExtGState). Substitui: `Tf`, `Tj`/`TJ`/`'`/`"`, `Tm`/`Td`/`TD`/`T*`.

**Critério de aceite A.8:**
- Reescrever um trecho não afeta o restante do PDF: `pdftotext old.pdf` e `pdftotext new.pdf` divergem **somente** no trecho editado.
- `qpdf --check` continua OK.

### A.9 Encoding do texto novo

Novo módulo `okular_pdf_edit_pkg/fonts/encode.py`:

```python
class EncodingStrategy(Enum):
    WINANSI = "winansi"          # 1 byte, ≤ 255 glifos, simple font
    MACROMAN = "macroman"
    IDENTITY_H = "identity_h"    # 2 bytes, CIDFont (Fase C)
    CUSTOM_DIFFERENCES = "differences"  # /Encoding com /Differences

def encode_text(
    text: str,
    subset: SubsetResult,
    strategy: EncodingStrategy,
) -> bytes:
    """Converte o novo texto na sequência de bytes para o operador Tj.
    Lança UnencodableError(unicode_codepoint=int) se algum char não
    estiver no subset."""
```

Para Fase A, usar `WINANSI` quando todos os codepoints ∈ WinAnsi (≤ 255 e mapeáveis). Para textos com caracteres fora de WinAnsi mas dentro do subset, usar `CUSTOM_DIFFERENCES` (gerar `/Encoding << /Type /Encoding /BaseEncoding /WinAnsiEncoding /Differences [...] >>`).

**Critério de aceite A.9:**
- `encode_text("Olá", subset, WINANSI)` produz bytes válidos onde `á` mapeia ao byte do WinAnsi.
- `encode_text("中", subset, WINANSI)` lança `UnencodableError` (faz parte do design — caller decide).

### A.10 Modelo C++: novos campos e dispatch

Em `~/okular/part/pdfeditmodel.h` (no `class PdfEditItem`):

```cpp
QString embeddedFontPolicy;        // "installable" | "editable" | "preview" | "no_subset" | ...
QString embeddedFontFileSubtype;   // "TrueType" | "CFF" | "Type1" | "CIDFontType0C" | "CIDFontType2"
bool fontIsCidfont = false;
QString fontFileSha256;            // 64-hex; identifica o FontFile original
QSet<int> embeddedGlyphUnicodes;   // codepoints presentes no subset original
bool textRebakeAvailable = false;  // true ⇒ FaseA pode reescrever
```

Em `fromInspectionObject`, ler estes do JSON do helper (campos novos a popular pelo `inspect-page`).

Novo predicado:

```cpp
bool PdfEditItem::hasPendingImportedTextRebake() const {
    if (type != Type::TextBox || removed || !textEdited || !textRebakeAvailable) return false;
    // Todos os codepoints do novo texto têm que estar no subset original
    for (QChar ch : text) {
        if (!embeddedGlyphUnicodes.contains(ch.unicode())) return false;
    }
    // streamOperationIndexes contíguos num único BT/ET (validação no helper)
    return !nativeMoveStreamIndexes().isEmpty();
}
```

Em `operationsJson()`, dispatch:

```cpp
if (item.hasPendingImportedTextRebake()) {
    operations.append(item.toTextRebakeOperation());
} else if (item.hasPendingImportedTextEdit()) {  // existente: Base14 simple
    operations.append(item.toOriginalTextOperation());
} else if (item.hasPendingImportedNativeMove()) { // existente
    /* emite N nativeMoveOnly */
} else if (...) /* ... */
```

Operação JSON `editOriginalTextRebake`:

```json
{
    "type": "editOriginalTextRebake",
    "page": 1,
    "fontResource": "/F2",
    "fontFileSha256": "abc123...",
    "streamOperationIndexes": [42, 43, 44],
    "btStartIndex": 38,
    "etEndIndex": 47,
    "oldText": "trapaceiro astuto",
    "text": "astuto trapaceiro",
    "fontSize": 11.0,
    "rect": [0.10, 0.40, 0.55, 0.42],
    "oldPdfRect": [50, 290, 230, 14]
}
```

**Critério de aceite A.10:**
- `operationsJson()` para item importado com `text != originalText` em fonte não-Base14 e todos os caracteres no `embeddedGlyphUnicodes` produz `editOriginalTextRebake`.
- Mesmo item, mas com caractere fora do subset, NÃO produz `editOriginalTextRebake`. Cai no `visualOriginalObject` (existente).

### A.11 UI gating

Em `~/okular/part/pageview.cpp`, no `updatePdfEditActions()`:
- Botão `Editar texto` (`pdfEditEditTextAction`) já existe e gateia em `canEditText()`.
- Estender `PdfEditItem::canEditText()`:

```cpp
bool PdfEditItem::canEditText() const {
    return type == Type::TextBox && (
        isEditableOverlay()
        || isEditableImportedText()                          // Base14 path existente
        || (textRebakeAvailable && embeddedFontPolicy != "no_subset" && embeddedFontPolicy != "restricted")
    );
}
```

UX feedback durante edição inline:
- Quando o usuário digita, o helper não é chamado a cada tecla — só no Apply.
- Ao tentar inserir um caractere fora do `embeddedGlyphUnicodes`: mostrar tooltip "Este caractere não está disponível na fonte embutida. Use Converter para overlay para mudar de fonte." (Fase B substitui esse warn por matching automático.)

**Critério de aceite A.11:**
- Em PDF de teste com Charter, clicar duplo num parágrafo abre o editor inline.
- Digitar caractere existente: aceita.
- Digitar caractere ausente: aceita visualmente, mas no Apply o item cai em `visualOriginalObject` com mensagem de status.

### A.12 Suite de testes Fase A

`tools/test_font_subset_embedding.py` (novo, ~600 linhas):

```python
class EmbeddingRightsTest:
    def test_charter_with_fstype_no_subset_is_blocked(self): ...
    def test_noto_sans_open_license_is_installable(self): ...

class FontExtractTest:
    def test_extract_truetype_from_fontfile2(self): ...
    def test_extract_cff_from_fontfile3_opentype(self): ...
    def test_extract_lookup_error_when_resource_missing(self): ...

class ResubsetTest:
    def test_resubset_preserves_glyph_count(self): ...
    def test_resubset_postscript_name_is_deterministic(self): ...
    def test_resubset_keeps_hinting(self): ...
    def test_resubset_missing_glyph_raises_with_codepoint(self): ...

class ToUnicodeTest:
    def test_simple_charter_subset_round_trips_via_pdftotext(self): ...
    def test_ligature_fi_maps_to_two_codepoints(self): ...
    def test_bfrange_used_for_contiguous_runs(self): ...

class CacheTest:
    def test_first_call_writes_to_cache(self): ...
    def test_second_call_reads_from_cache(self): ...
    def test_lru_eviction_above_max_size(self): ...

class InstallTest:
    def test_install_adds_font_to_page_resources(self): ...
    def test_install_does_not_remove_original_font(self): ...
    def test_install_creates_unique_resource_name(self): ...

class RebakeTest:
    def test_rebake_simple_paragraph_charter(self): ...
    def test_rebake_preserves_other_pages(self): ...
    def test_rebake_aborts_when_glyphs_outside_subset(self): ...
    def test_rebake_in_cidfont_falls_back_to_visual_in_phase_a(self): ...

class IntegrationTest:
    def test_phase_a_full_round_trip_charter(self): ...
    def test_phase_a_does_not_regress_base14_path(self): ...
    def test_phase_a_does_not_regress_visual_fallback_path(self): ...
```

`autotests/pdfeditmodeltest.cpp` (estendido nesta entrega em vez de criar arquivo separado):
- Valida que `fromInspectionObject` lê os campos novos.
- Valida que `canEditText()` aceita texto importado com `textRebakeAvailable`.
- Valida `operationsJson()` dispatch para `editOriginalTextRebake` quando o glyph-set cobre o texto novo.
- Valida fallback visual por `visualOriginalObject` + overlay quando o texto novo contém caractere fora do subset.

**Critério de aceite A.12:**
- 100% dos testes implementados passam.
- `/usr/bin/python3.14 tools/test_okular_pdf_edit.py`: 49/49 OK.
- `/usr/bin/python3.14 tools/test_font_subset_embedding.py`: 11/11 OK.
- `pdfeditmodeltest`: 18/18 OK.

### A.13 Validação manual obrigatória antes do release

Para cada uma destas fixtures, executar manualmente:

1. Abrir cópia descartável no Okular.
2. Editar um parágrafo (rearranjar palavras, mas só com caracteres já presentes).
3. Salvar.
4. Fechar e reabrir.
5. Confirmar:
   - Texto continua selecionável (Ctrl+A).
   - Busca acha o texto novo (Ctrl+F).
   - `pdffonts -e` mostra a fonte original + subset novo.
   - Tamanho do PDF cresceu em < 100 KB.
   - `qpdf --check` é OK.

Fixtures obrigatórias:
- `weasyprint-charter-paragraph.pdf`
- `latex-cmr10-formula.pdf`
- `word-times-cidfont.pdf` ⇒ deve cair no fallback visual com mensagem `cidfont-unsupported-in-phase-a`.

### A.14 Limites conhecidos da Fase A (documentar no changelog)

- Edição de texto **não pode adicionar caracteres** fora do subset original.
- Type0/CIDFont continua no fallback visual (Fase C).
- PDFs com `/Encrypt` continuam no fallback visual.
- Fontes com `OS/2.fsType` restritivo continuam no fallback visual.
- Reescrita assume que todos os indexes editados estão num único bloco BT/ET (Fase D pode estender).

### A.15 Rollback Fase A

- `sudo install ... okularpart.so.backup-before-phase-a-<TS> ...`
- `cp ~/.local/bin/okular-pdf-edit.backup-before-phase-a-<TS> ~/.local/bin/okular-pdf-edit`
- O cache em `~/.cache/okular-pdf-edit/fonts/` pode ser removido com `rm -rf` sem prejuízo.

---

## Fase B — Adição de glifos via fontconfig matching

**Status (2026-05-09): concluída no fork local.** Entregue com módulo `fonts/match.py`, fallback automático no helper `editOriginalTextRebake`, cache para fontes de sistema, herança pós-cache das métricas da fonte embutida original, telemetria `fontSystemMatches`, regressões Python para cedilha nova e regressão C++ garantindo que o modelo serializa rebake em vez de fallback visual. A decisão de matching permanece conservadora: similaridade mínima efetiva de 0.7 e rejeição limpa quando `fc-match` não encontra fonte com cobertura/direitos adequados.

**Objetivo:** quando o usuário digita um caractere ausente do subset original, em vez de cair no fallback visual, o helper localiza a fonte original (ou similar) no sistema, re-subseta com glifo extra, e completa a edição.

**Cenário coberto:** usuário muda "trapaceiro" para "trapaçeiro" (acrescenta `ç` que não estava no subset). A fonte é Charter; sistema tem Charter Regular OFL via `pacman -S charter-fonts`. Helper encontra, re-subseta com `ç` adicional, embuti.

**Cenário NÃO coberto:** scripts complexos (Árabe, Devanagari) que precisam de shaping. Fica para Fase C.

### B.1 Integração com fontconfig

Novo módulo `okular_pdf_edit_pkg/fonts/match.py`:

```python
@dataclass
class FontMatchCandidate:
    file_path: Path
    family: str
    style: str
    weight: int
    similarity: float        # 0..1; 1.0 = exato, 0.5 = mesma família/estilo só, 0 = nada
    cmap_unicodes: frozenset[int]
    decision: EmbeddingDecision

def find_system_fonts_for(
    embedded: EmbeddedFontRef,
    required_unicodes: frozenset[int],
) -> list[FontMatchCandidate]:
    """Consulta fontconfig (via subprocess `fc-match -s -f '%{file}|%{family}|%{style}|%{weight}\n' '<query>'`)
    e devolve candidatas ordenadas por similarity descendente.
    Filtra por can_subset=True. Filtra por cmap contendo required_unicodes."""
```

Estratégia de query:
1. Tentar `fc-match -s "<raw_base_name>:style=<derived_style>"` com `<raw_base_name>` = nome sem o prefixo de subset (`CharterBT-Roman` → `Charter`).
2. Se falhar (similarity < 0.5), tentar `fc-match -s ":family=<family>:weight=<weight>:slant=<slant>"`.
3. Se falhar, tentar match relaxado: mesma família genérica (serif/sans/mono) + peso similar.
4. Se nenhuma > 0.5, devolver lista vazia → caller cai no overlay.

`derived_style` é heurístico: nome contendo `Bold` → Bold; `Italic`/`Oblique` → Italic; etc.

**Critério de aceite B.1:**
- Em sistema com `tlmgr install charter` ou `pacman -S adobe-source-serif-pro-fonts`, `find_system_fonts_for` em fixture WeasyPrint-Charter retorna pelo menos 1 candidata com similarity ≥ 0.7.
- Em sistema sem fonte similar instalada, retorna lista vazia (não falha).

### B.2 Re-subset com glifos novos

Em `subset.py`, novo método:

```python
def subset_from_system_match(
    candidate: FontMatchCandidate,
    union_unicodes: frozenset[int],
    inherit_metrics_from: EmbeddedFontRef | None = None,
) -> SubsetResult:
    """Faz subset da fonte do sistema com union_unicodes.
    Se inherit_metrics_from definido, ajusta ascent/descent/cap-height
    do FontDescriptor para casar com os do PDF original (evita reflow
    visual)."""
```

Cuidado: a fonte do sistema pode não ter as mesmas métricas do FontFile original (ex.: o original usou subset com FontMatrix custom). Para minimizar reflow visual:
- Use `head.unitsPerEm` e `OS/2.usWinAscent/usWinDescent` do **original** ao construir o `/FontDescriptor` do novo subset.
- Se a divergência > 5%, log warning e marcar `metrics_mismatch=True` no resultado para a UI exibir aviso.

**Critério de aceite B.2:**
- Em fixture Charter + add `ç`, gera subset com glifo `ç` válido.
- Métricas (Ascent, Descent) do novo descriptor batem com o original em ±2%.

### B.3 Pipeline completo de edição com adição

Em `apply.py`, refatorar `editOriginalTextRebake`:

1. Calcula `required_unicodes` = Unicode set do novo texto.
2. `extra = required_unicodes - embedded_unicodes`.
3. Se `extra` vazio: caminho A (re-subset preservando).
4. Se `extra` não-vazio:
   a. Tenta `find_system_fonts_for(extra)`.
   b. Se candidata top com similarity ≥ 0.7: faz `subset_from_system_match` com `union_unicodes = embedded ∪ required`.
   c. Senão: aborta com erro estruturado `MissingGlyphsAndNoSystemMatch(missing=set, attempted_candidates=list)` ⇒ caller cai em `visualOriginalObject` ou sugere overlay.

**Critério de aceite B.3:**
- Edição que adiciona caractere existente em fonte do sistema: round-trip OK; novo subset embutido contém o caractere; texto continua selecionável.
- Edição que adiciona caractere onde fonte do sistema não casa: cai em fallback visual com mensagem específica no status.

### B.4 UX da adição de glifos

Em `pageview.cpp`:
- Durante edição inline, ao usuário digitar um char ausente: tooltip muda de "use Converter para overlay" para "este caractere usará a fonte do sistema mais próxima — pode haver pequena diferença visual" se houver match disponível.
- Ao salvar, se ocorreu match com similarity < 0.9, mostrar diálogo: "Caracteres adicionados foram embutidos com fonte similar (X). Aceitar / Cancelar / Converter trecho para overlay?".

A consulta de match para a tooltip não pode bloquear a UI: rodar em thread/QFutureWatcher, com debounce de 200ms.

**Critério de aceite B.4:**
- Tooltip atualiza dentro de 300ms ao digitar.
- Diálogo de confirmação aparece corretamente em fixtures com fonte ausente vs presente.

### B.5 Suite de testes Fase B

```python
class FontConfigMatchTest:
    def test_find_charter_when_system_has_it(self): ...
    def test_find_returns_empty_when_system_lacks_font(self): ...
    def test_similarity_prefers_exact_family_over_generic(self): ...
    def test_match_filters_out_no_subset_fonts(self): ...

class SystemSubsetTest:
    def test_subset_with_extra_unicode_includes_glyph(self): ...
    def test_subset_inherits_metrics_from_original(self): ...
    def test_subset_warns_on_metrics_mismatch_above_5pct(self): ...

class PhaseBIntegrationTest:
    def test_edit_adds_cedilla_in_charter_with_system_font(self): ...
    def test_edit_falls_back_to_visual_when_no_system_match(self): ...
    def test_edit_does_not_regress_phase_a_in_subset_only_case(self): ...
```

### B.6 Limites Fase B

**Estado após implementação:** os limites abaixo continuam válidos e definem a fronteira para a Fase C.

- Apenas scripts onde Unicode ↔ glifo é 1:1 (Latim, Cirílico, Grego, Hebraico básico).
- Sem shaping: ligaturas e formas contextuais que existiam no original podem se perder ao reembutir.
- Sem suporte a Variable Fonts (variável instance pinning fica para Fase D).

---

## Fase C — Shaping com uharfbuzz e CIDFont completo

**Objetivo:** suportar edição de texto em scripts complexos (Árabe, Devanagari, CJK) e em PDFs que usam Type0/CIDFont (a maioria dos PDFs modernos do Word, LaTeX-XeTeX, WeasyPrint v60+).

### C.1 Dependência: uharfbuzz

Adicionar dependência opcional via `import uharfbuzz`. Sem ela, Fase C inteira degrada para Fase B (caindo em fallback para scripts complexos).

Pacotes: `pip install uharfbuzz` ou `paru -S python-uharfbuzz` (AUR).

### C.2 Shaping pipeline

Novo módulo `okular_pdf_edit_pkg/fonts/shaping.py`:

```python
@dataclass
class ShapedRun:
    glyph_ids: list[int]
    cluster: list[int]            # índice no Unicode original
    x_advances: list[float]
    y_advances: list[float]
    x_offsets: list[float]
    y_offsets: list[float]

def shape_text(
    text: str,
    font_bytes: bytes,
    script: str,            # ISO 15924 (e.g. "Latn", "Arab", "Deva")
    direction: str,         # "ltr" | "rtl" | "ttb"
    language: str,          # BCP 47
    features: dict[str, bool] | None = None,
) -> list[ShapedRun]:
    """Shape o texto via HarfBuzz. Detecção automática de script via
    unicodedata2 se script="auto"."""
```

### C.3 CIDFont — escrita do content stream

Novo módulo `okular_pdf_edit_pkg/fonts/cid.py`:

```python
def install_cidfont_subset(
    pdf, page,
    original_ref: EmbeddedFontRef,
    subset: SubsetResult,
    glyph_to_unicode_inverse: dict[int, tuple[int, ...]],  # CID -> Unicode (para ToUnicode)
) -> InstalledFont:
    """Cria estrutura Type0:
        /Font Type0 ⇒ /DescendantFonts [CIDFontType0 ou CIDFontType2]
        /Encoding /Identity-H
        /CIDToGIDMap /Identity (ou stream custom)
        /ToUnicode (CMap construído a partir de glyph_to_unicode_inverse)
    """
```

Encoding `IDENTITY_H`: bytes no stream são CID big-endian de 2 bytes. Para escrever "café" em CIDFont:
1. `shape_text("café", subset.font_bytes, "Latn", "ltr", "pt")` ⇒ lista de glyph_ids.
2. Cada glyph_id é o CID (Identity-H significa CID == GID).
3. Bytes no stream: `<CID0_hi CID0_lo CID1_hi CID1_lo ...>` em hex string PDF.

```pdf
(café) Tj                    % SIMPLE FONT (1-byte WinAnsi)
<00420061006600E9> Tj        % CIDFONT IDENTITY-H (2-byte CIDs)
```

**Critério de aceite C.3:**
- PDF Type0 fixture (`word-times-cidfont.pdf`) edita-se preservando texto selecionável.
- `pdftotext` extrai o texto novo corretamente.

### C.4 Bidi para RTL

PDF não tem bidi nativo: a ordem do stream é a ordem visual. Para texto Árabe/Hebraico, o helper precisa:
1. Aplicar UAX#9 (Unicode Bidirectional Algorithm) ao texto lógico do usuário.
2. Reordenar para visual order.
3. Shape cada run.

Biblioteca: `python-bidi` ou implementar com `unicodedata.bidirectional()`.

### C.5 Limites Fase C

- Scripts em que HarfBuzz tem suporte completo (todos os principais).
- PDFs com CIDFontType0 (CFF) e CIDFontType2 (TrueType).
- NÃO cobre Vertical writing modes complexos (ttb com bouseki). Fica para futuro.

---

## Fase D — Cache, performance, UX polish

### D.1 Cache cross-edit

Subset gerado para edição A pode ser reutilizado para edição B se ambas no mesmo PDF, mesma fonte, mesmo glyph-set. Hoje, Fase A já cacheia por fonte+unicodes; Fase D adiciona um nível: dentro da mesma sessão de Apply, agrupar edições por fonte e gerar **um subset único** por fonte cobrindo a união dos requisitos.

### D.2 Multi-bloco BT/ET

Se uma única edição cobre múltiplos blocos BT/ET, dividir em sub-edições e aplicar separadamente.

### D.3 Variable fonts

Se o original é variable font, pinar para a instância usada (`fvar` axis values do `Tf`).

### D.4 Otimização incremental

Se o PDF tem 50 fontes embutidas e o usuário só editou 1, não re-processar as 49 outras.

### D.5 Telemetria local (opt-in)

Logger estruturado em `~/.cache/okular-pdf-edit/edits.log`:
- Para cada edição, registra: fonte, glyph-set delta, tempo de subset, fallback ou sucesso, tamanho final.
- Util para debug e tuning futuro.

---

## Matriz de fixtures e como criar

Salvas em `~/okular/fixtures/pdfs/`. Criação reproduzível por scripts em `~/okular/fixtures/scripts/`.

### F1. `weasyprint-charter-paragraph.pdf`
```bash
# scripts/build_weasyprint_charter.py
import weasyprint
weasyprint.HTML(string='<p style="font-family: Charter, serif; font-size: 11pt">trapaceiro astuto (trickster) responsável...</p>').write_pdf('weasyprint-charter-paragraph.pdf')
```
Premissa: `pip install weasyprint` + fontconfig com Charter ou similar.

### F2. `latex-cmr10-formula.pdf`
```bash
# scripts/build_latex_cmr10.tex
\documentclass{article}
\begin{document}
\begin{equation} f(x) = \int_0^\infty e^{-t^2}\,dt \end{equation}
\end{document}
```
Compila com `pdflatex`.

### F3. `word-times-cidfont.pdf`
Salvo manualmente do LibreOffice Writer com fonte Times New Roman (Type0 CID em PDF/A export). Versionar binário.

### F4. `cjk-noto-paragraph.pdf`
WeasyPrint com `font-family: 'Noto Sans CJK SC'` e texto chinês simples ("中文测试段落").

### F5. `arabic-amiri-paragraph.pdf`
WeasyPrint com fonte Amiri e texto árabe.

### F6. `charter-no-subsetting.pdf`
PDF construído manualmente com `pikepdf` embutindo um TTF cujo `OS/2.fsType=0x0008`.

Cada fixture vem com um arquivo `.expected.json` descrevendo o que `inspect-page` deve retornar — base de testes de regressão.

---

## Comandos de validação reutilizáveis

```bash
# Estrutura íntegra
qpdf --check input.pdf

# Lista de fontes
pdffonts -e input.pdf

# Texto extraível
pdftotext input.pdf - | head -50

# Tamanho de stream e objetos
qpdf --json --json-key=objects input.pdf | jq '.objects | length'

# Diff visual de páginas (comparar render antes/depois)
pdftoppm -r 150 -f 1 -l 1 -png old.pdf old-page
pdftoppm -r 150 -f 1 -l 1 -png new.pdf new-page
compare -metric AE old-page-1.png new-page-1.png diff.png

# Cache hit (medindo tempo)
time python -m okular_pdf_edit_pkg.cli inspect-page input.pdf --page 1 > /dev/null
```

Adicionar a `~/okular/fixtures/scripts/validate.sh` chamável por CI/agentes.

---

## Riscos e mitigações

| Risco | Probabilidade | Impacto | Mitigação |
|---|---|---|---|
| FontTools subset corrompe CFF embutido em /FontFile3 | Média | Alto (PDF não abre) | Validar com `qpdf --check` em CI; fixture obrigatória em cada release |
| Poppler renderiza subset diferente do original | Média | Médio (diferença visual) | Diff de render obrigatório; permitir tolerância < 1% pixels |
| Fonte do sistema casa errado (visual diferente) | Alta | Médio | Mostrar similarity ao usuário; diálogo de confirmação para < 0.9 |
| Cache cresce sem limite | Alta | Baixo | LRU com teto configurável (P4) |
| HarfBuzz API muda | Baixa | Alto | Pinar versão mínima; testes de smoke por release |
| PDFs com /Encrypt corrompem | Baixa | Alto | Detectar e abortar para fallback visual (P8) |
| Processo de subset trava em fonte malformada | Baixa | Médio | Subprocess com timeout de 30s; fallback ao visual |

---

## Cronograma realista

Assumindo um único agente de IA + revisão humana por fase, ~10h/semana de execução real:

| Fase | Esforço total | Calendário | Marco |
|---|---|---|---|
| A | 50-60h | 5-6 semanas | Edição inline em fonte não-Base14 com subset preservado |
| B | 40-50h | 4-5 semanas | Adição de caracteres com matching fontconfig |
| C | 60-80h | 6-8 semanas | CJK/Árabe + Type0/CIDFont |
| D | 30-40h | 3-4 semanas | Cache cross-edit, multi-BT, otimizações |

Total: ~180-230h, 18-23 semanas. Plano original sugeria 5-6 semanas — irreal.

Nada impede A ser mergeado e released antes de B começar; cada fase tem changelog próprio.

---

## Glossário (para agentes que não viram a spec PDF)

- **Base14**: as 14 fontes padrão PDF (Helvetica, Times-Roman, Courier — 3 famílias × 4 estilos + 2 simbólicas) que todo viewer suporta nativamente sem embedding.
- **/FontFile, /FontFile2, /FontFile3**: streams com bytes da fonte embutida. Type1, TrueType, OpenType/CFF respectivamente.
- **/FontDescriptor**: metadados (FontBBox, Ascent, Descent, ItalicAngle, etc.) que o viewer usa para layout.
- **Type0 / CIDFont**: fonte composta — `/Font /Type0` aponta para `/DescendantFonts [<CIDFont>]`. Bytes no stream são CIDs (geralmente 2 bytes), encoding `/Identity-H` ou via `/Encoding` CMap.
- **CID (Character ID)**: índice na fonte composta. Em `/Identity-H`, CID == glyph index.
- **GID (Glyph ID)**: índice no glyph store da fonte (cmap → GID em simple fonts; CIDToGIDMap em CIDFontType2).
- **ToUnicode CMap**: stream que mapeia bytes do content stream → sequência Unicode. Necessário para texto extraível e busca.
- **OS/2.fsType**: 16 bits no header da fonte que codificam direitos de embedding.
- **fontTools.subset**: ferramenta CLI/API que reduz uma fonte ao mínimo de glifos+tabelas necessários para um subset Unicode dado.
- **Shaping**: transformação de Unicode → sequência de glyph IDs respeitando GSUB (substituições) e GPOS (posicionamento). Crítico para Árabe, Devanagari, CJK com ligaturas.
- **HarfBuzz**: biblioteca C de shaping; `uharfbuzz` é o binding Python.

---

## Apêndice: contrato JSON estendido (ao final da Fase A)

`inspect-page` adiciona aos objetos de texto:

```json
{
    "type": "text",
    "...": "...",
    "fontResource": "/F2",
    "fontFileSha256": "abc...",
    "fontFileSubtype": "OpenType",
    "embeddedFontPolicy": "installable",
    "fontIsCidfont": false,
    "embeddedGlyphUnicodes": [65, 66, 67, 97, 98, 99, ...],
    "textRebakeAvailable": true
}
```

Operação `editOriginalTextRebake` (já mostrada em A.10).

`apply` retorna:

```json
{
    "ok": true,
    "operations": 3,
    "textEdits": 2,
    "shapeEdits": 0,
    "visualFallbacks": 0,
    "rebakes": 1,
    "fontSubsetsCreated": 1,
    "fontCacheHits": 1,
    "warnings": []
}
```

---

## Checklist de release por fase

Antes de mergear cada fase no branch `main` do fork:

- [ ] Suite Python: 100% verde
- [ ] Suite C++ (`pdfeditmodeltest`): 100% verde
- [ ] Validação manual em todas as fixtures relevantes
- [ ] `qpdf --check` em todos os PDFs de saída
- [ ] `pdffonts -e` mostra subsets esperados
- [ ] Diff visual ≤ 1% em fixtures
- [ ] Changelog em `~/okular/OKULAR_AI_TRANSLATION_CHANGELOG.md`
- [ ] Backup de plugin/helper em `/usr/lib/qt6/plugins/kf6/parts/okularpart.so.backup-before-phase-X-<TS>` e em runtime helpers
- [ ] `~/SYSTEM_CHANGELOG.md` atualizado
- [ ] Push do projeto E dos dotfiles
- [ ] Limpeza do cache local opcional (não obrigatória)
