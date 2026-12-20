# Plano de desenvolvimento da feature de edição de PDFs

> Versão 2 (2026-05-08). Substitui o plano linear escrito por ChatGPT 5.5 Pro em 2026-05-06 (preservado em `PDF_EDITING_DEVELOPMENT_PLAN_v1_2026-05-06.md`). Este plano reorganiza o trabalho em **trilhas paralelas de capacidade** em vez de fases sequenciais, articula os princípios de arquitetura e qualidade que vieram da experiência prática de implementação, e expande o escopo para refletir o que de fato é necessário para igualar Foxit Editor / Adobe Acrobat Pro.

## Sumário

- [Onde estamos e onde queremos chegar](#onde-estamos-e-onde-queremos-chegar)
- [North Star e não-objetivos](#north-star-e-não-objetivos)
- [Princípios de arquitetura](#princípios-de-arquitetura)
- [Princípios de qualidade engineering](#princípios-de-qualidade-engineering)
- [Trilhas de capacidade](#trilhas-de-capacidade)
  - [Trilha 0: Plataforma e infraestrutura de qualidade](#trilha-0-plataforma-e-infraestrutura-de-qualidade)
  - [Trilha A: Edição de objetos](#trilha-a-edição-de-objetos)
  - [Trilha B: Reflow de texto](#trilha-b-reflow-de-texto)
  - [Trilha C: Operações de página](#trilha-c-operações-de-página)
  - [Trilha D: Formulários](#trilha-d-formulários)
  - [Trilha E: Comments e colaboração](#trilha-e-comments-e-colaboração)
  - [Trilha F: Redaction e segurança](#trilha-f-redaction-e-segurança)
  - [Trilha G: OCR e acessibilidade](#trilha-g-ocr-e-acessibilidade)
  - [Trilha H: Assistente de IA](#trilha-h-assistente-de-ia)
  - [Trilha I: Conversão e batch](#trilha-i-conversão-e-batch)
  - [Trilha J: Performance e otimização](#trilha-j-performance-e-otimização)
- [Side Quests indexadas](#side-quests-indexadas)
- [Dashboard de progresso](#dashboard-de-progresso)
- [Definition of Done](#definition-of-done)
- [Architecture Decision Records (ADRs)](#architecture-decision-records-adrs)
- [Não-objetivos e armadilhas conhecidas](#não-objetivos-e-armadilhas-conhecidas)
- [Glossário PDF](#glossário-pdf)

---

## Onde estamos e onde queremos chegar

### Status quo (2026-05-08)

O fork tem um modo `Editar PDF` funcional. Em ordem de profundidade:

- **Overlays** (Fase 1 do plano antigo, **concluída**): inserção de texto, formas, imagens, whiteout, freehand, redaction visual; edição inline com QTextEdit; seleção múltipla com Ctrl+clique; agrupamento operacional; snapping/guias; clipboard real entre páginas; drag entre páginas; undo/redo profundo; presets de estilo persistentes; embedding inicial de fontes do sistema via fontconfig+fontTools.
- **Importação de objetos originais** (Fase 2 do plano antigo, **substancialmente concluída**): inspecionar `/Contents` via pikepdf; mapear texto/retângulos/elipses/imagens em `PdfEditItem`; agrupar `Tj`/`TJ` adjacentes na mesma linha (heurística + refinamento PyMuPDF opcional); editar texto Base14 simples via `editOriginalText`; mover texto importado de **qualquer fonte** via reescrita de `Tm` (preserva selecionabilidade e tamanho do arquivo); resize de retângulos/elipses no padrão do helper; resize visual de imagens; excluir objetos quando há índice de stream seguro; fallback visual universal (whiteout + crop raster) para objetos complexos; conversão para overlay editável; whiteout adaptativo ao fundo da página em tempo real durante drag.
- **OCR opcional** (parte da Fase 6): `--ocr-fallback` no helper inspeciona páginas só-imagem via ocrmypdf temporário (objetos OCR são visual-only).
- **Organize páginas** (parte da Fase 7): dashboard com drag-and-drop, miniaturas, seleção múltipla, inserir/extrair/remover páginas.
- **Bookmarks nativos** (paralelo): criar/renomear/remover/drag outlines via helper Python `okular-native-bookmark`.
- **IA**: OpenAI e Gemini integrados; Claude/Anthropic ainda planejado; `Resumo local do PDF` heurístico.
- **Side Quest 1** (proposto, não iniciado): pipeline completo de subset/embedding de fontes para edição inline de texto não-Base14; documento detalhado em `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md`.

### Onde a distância para Foxit/Acrobat ainda é grande

1. **Reflow de texto**: editar um parágrafo e ele se requebrar com novo line-break. Acrobat tem; Foxit tem; nós não temos. Open source não oferece pronto, mas **podemos construir** com HarfBuzz + algoritmo Knuth-Plass.
2. **Edição vetorial real**: editar pontos de Bézier, boolean ops em paths, conversão texto→path, extrusão. Hoje só movemos retângulos e elipses simples.
3. **Formulários**: detectar, editar, criar campos AcroForm; ações JavaScript; submit/import de dados.
4. **Redaction sanitizante**: hoje é overlay visual ("Tarja visual"); precisa virar redaction real que apaga bytes do content stream e do CMap, com varredura de XMP/JS/anexos.
5. **Compare documents**: diff visual entre versões com highlight de mudanças.
6. **Comments threads** completos: reply, resolve, import/export FDF/XFDF.
7. **Digital signatures**: criar campos, validar cadeia de certificados, certificar (signature with locked permissions).
8. **Accessibility (PDF/UA)**: tags estruturais, alt text, ordem de leitura.
9. **AI Assistant** profundo: editar com IA (rephrase/translate diretamente no documento), summarize, smart redaction (achar PII).
10. **Tabelas**: editar célula a célula, adicionar/remover linhas/colunas.
11. **Conversão fiel**: PDF→DOCX preservando layout, PDF→XLSX extraindo tabelas.
12. **Headers/footers/Bates**: numeração legal, marca-d'água em batch.

### Insight central

Plano antigo tratava o desafio como sequência: "Fase 1 → 2 → 3 → ... → 8". Isso não casa com a realidade. Edição PDF profissional é um **portfolio de ~10 capacidades paralelas**. Algumas dependem entre si (reflow depende de subset/embedding de fontes), mas a maioria pode ser desenvolvida em paralelo por agentes diferentes sem se sobreporem.

A reorganização deste plano em **trilhas** reflete isso: cada trilha é um eixo de produto independente, com side quests internas, marcos próprios, e definition of done específica.

---

## North Star e não-objetivos

### North Star

**Tornar este fork do Okular o melhor editor de PDF para Linux/KDE em qualidade prática para os fluxos de trabalho de Ricardo (acadêmico, técnico, multilíngue), com paridade funcional substancial com Foxit Editor / Adobe Acrobat Pro nas capacidades centrais (edição de texto, redaction, formulários, OCR, accessibility), valor diferencial em capacidades onde open source/local/scriptável vence (privacidade, AI multi-provedor, integração KDE nativa, OFL fonts, sem telemetria), e qualidade de implementação que respeite o invariante PDF (selecionabilidade, accessibility, file integrity).**

Em uma frase: **editor de PDF profissional, local, scriptável, KDE-native, sem trade-off de qualidade comparado aos proprietários.**

### Não-objetivos (escolhas explícitas que NÃO faremos)

Listar não-objetivos é parte do compromisso de qualidade. Tentar fazer tudo dilui o que importa.

1. **Não competir com Adobe Sign / DocuSign** (workflow de assinatura colaborativa em nuvem). Suportamos **criar e validar** assinaturas digitais localmente; não criamos plataforma de coleta.
2. **Não competir com Adobe Stock / Adobe Express** (recursos criativos integrados). Nada de banco de imagens nem AI generativa de figuras embutida.
3. **Não suportar 3D PDFs** (U3D, PRC). Mercado nicho; complexidade enorme.
4. **Não suportar Rich Media** (vídeo/áudio embutido com Flash legado, formulários XFA dinâmicos completos). XFA estática (renderizada) é OK; dinâmica é descontinuada pela Adobe.
5. **Não fazer telemetria remota**. Logs ficam em `~/.cache/okular-pdf-edit/` e o usuário escolhe se compartilha.
6. **Não usar nuvem para nenhuma operação core**. AI assistant pode opcionalmente chamar API externa quando o usuário consentir; tudo mais é local.
7. **Não tentar igualar PDF/X print production** (separação CMYK + ICC + spot colors + preflight). É o nicho onde Adobe domina por décadas; não vale a pena entrar.
8. **Não suportar PDF/E (engineering CAD)**. Nicho específico.
9. **Não fazer OCR online** (Acrobat tem OCR Cloud). Tesseract + ocrmypdf locais são suficientes.
10. **Não criar formato proprietário** para anotações/comentários. Tudo segue spec PDF.
11. **Não substituir LaTeX/typesetting**. Editamos PDF; não somos editor de documentos.

### O que sim queremos vencer

- Linux native (sem rodar via Wine, sem Snap, sem Flatpak obrigatório).
- KDE integration (KIO, KWallet, KXMLGUI, native dialogs).
- Open formats (OFL fonts, AGPL/GPL/MPL stack onde possível).
- Scriptable (helpers Python expostos como CLI; agentes de IA podem automatizar).
- AI-flexible (qualquer provedor que tenha API; OpenAI, Anthropic, Gemini, local via LM Studio/Ollama).
- File integrity (cada operação preserva selecionabilidade, accessibility, signatures válidas — ou avisa o usuário antes de quebrar).

---

## Princípios de arquitetura

Princípios são contratos: agentes que tocarem no projeto devem honrá-los. Cada princípio veio de uma armadilha real.

### A1. Helper Python como engine de mutação

**Razão:** o ecossistema PDF Python (pikepdf, fontTools, PyMuPDF, ocrmypdf, pypdf, reportlab) é incomparavelmente mais maduro e produtivo que C++. Implementar diretamente em C++ usando PoDoFo (como o plano v1 sugeria) seria reescrever do zero o que já existe em alta qualidade.

**Implicação:** todo write para o PDF passa por `tools/okular-pdf-edit` (e helpers irmãos como `okular-native-bookmark`). O C++ só lê (via Poppler) e gera comandos JSON.

**Não-implicação:** não significa que C++ é dispensável. C++ tem o modelo de sessão (`PdfEditModel`), a UI, o protocolo de undo/redo local, e a coordenação com Poppler. Helper é puramente stateless por chamada.

### A2. Modelo C++ como single source of truth da sessão

`PdfEditModel` mantém o estado da sessão de edição: itens, seleção, agrupamento, undo stack, dirty flag. Helper é stateless: cada chamada recebe operações JSON, aplica em arquivo temporário, devolve resultado.

**Implicação:** undo/redo é local em C++, não toca o disco. Helper NÃO tem cache de operações pendentes.

### A3. PDF original imutável até `Salvar`

Toda edição é em modelo C++. Quando o usuário aciona `Salvar`, o helper recebe operações + `basePdf` (cópia íntegra) e produz arquivo novo. Não fazemos auto-save de edição parcial no PDF.

**Implicação prática:** a UI mostra "operações pendentes"; o usuário pode cancelar tudo via `Descartar`. Há uma exceção: `Aplicar` força commit antes de fechar.

**Razão:** PDFs assinados, certificados, com formulários em uso — qualquer mutação prematura quebra invariantes. Esperar até o save consciente é o padrão de Acrobat também.

### A4. Operações declarativas, atomicamente cancelaveis

O JSON do helper é uma lista de operações com semântica fechada (`addText`, `editOriginalText`, `nativeMoveOnly`, `visualOriginalObject`, etc.). Cada operação:

- É independente das outras na ordem do helper (helper sorteia por página + zOrder).
- Falha cedo (validação) ou aplica completamente.
- Nunca deixa o PDF parcialmente modificado: se uma operação falhar, o helper aborta antes de fazer `os.replace` para o arquivo final.

**Razão:** operações são feitas em arquivo temporário (`<pdf>.<random>.tmp`); só viram canônicas no `os.replace` final. Falha ⇒ usuário continua com o PDF original intocado.

### A5. Caminhos múltiplos com fallback explícito

Para edição de objetos importados, hoje temos:

1. **Native edit** (`editOriginalText` com Base14): texto reescrito no stream.
2. **Native move** (`nativeMoveOnly`): só `Tm` injetado.
3. **Native delete** (`deleteOriginalObject`): operadores removidos do stream.
4. **Native rebake** (Side Quest 1, futuro): texto + fonte subsetada reembutida.
5. **Visual fallback** (`visualOriginalObject`): whiteout + crop raster.

A política é: tentar do mais preservador ao menos. Cada operação importada tem um `policy` que documenta qual caminho foi escolhido e por quê. Logado em `applied["operationsLog"]` (a adicionar).

### A6. Cache é entregável, não otimização posterior

Operações caras (subset de fontes, render de preview) são cacheadas em `~/.cache/okular-pdf-edit/`. Cache key é determinística (sha256 do input + versão do schema). Sem cache, save de PDFs grandes vira inviável.

### A7. Uma decisão é melhor que duas opções

Em pontos de design, evitamos toggles do tipo "Modo simples/avançado". Cada decisão é tomada no design e justificada em ADR. Toggles são tela última de UX para o usuário, não para o agente.

### A8. PDF é eternamente mais complicado que parece

Cada fase de implementação descobre que algo "óbvio" (PDF rotation, page crop box, content stream slicing, neutralize inherited CTM) é um redemoinho. Protege-se com:

- Render Diff Test obrigatório (princípio Q1).
- Fixture suite que cresce a cada bug encontrado.
- Helper conservador: na dúvida, fallback visual. Não tente ser esperto e quebrar o PDF.

### A9. Render Poppler não é canônico para validação

Poppler é o renderer atual; pode ter bugs ou pode renderizar de forma diferente do mupdf/Acrobat. Para validação de saída crítica (redaction, signatures), comparar com pelo menos dois renderers (Poppler + mupdf). Adotaremos isso para Trilha F (Redaction).

### A10. Reflow não é magia: é Knuth-Plass + HarfBuzz

A capacidade central que o plano v1 chamou de "não disponível em open source" é, na verdade, implementável. A escolha conservadora é não tentar; a escolha bold é construir. Side Quest 2 (proposta neste plano) define o roteiro.

---

## Princípios de qualidade engineering

Estes complementam os de arquitetura. São o que separa "edição PDF amadora" de "edição PDF profissional".

### Q1. Render Diff Test (RDT) como sentinel

**Política:** toda mudança que afeta saída de PDF passa por RDT. Rodar:

```bash
pdftoppm -r 150 -f 1 -l N before.pdf before-page
pdftoppm -r 150 -f 1 -l N after.pdf after-page
compare -metric AE before-page-N.png after-page-N.png diff.png
```

Tolerância: páginas tocadas pela edição diferem dentro de bounding box conhecido; páginas não tocadas devem ter `AE < 0.001 * total_pixels`. Falha ⇒ rejeitar.

**Implementação Trilha 0:** `tools/render_diff_test.py` automatiza, integrado a CI.

### Q2. Content Stream Invariants (CSI)

Cada edição que mexe em content stream deve preservar invariantes:

- `qpdf --check` passa sem warnings críticos.
- `pdftotext` extrai texto válido.
- Outline e bookmarks intocados.
- Form fields ainda referenciam coordenadas válidas.
- Total de páginas igual (a menos que a operação seja explicitamente de página).

**Implementação Trilha 0:** `tools/csi_check.py` roda em CI.

### Q3. Fixture-driven development

Cada feature começa com fixtures (PDFs sintéticos com casos cobertos). Fixtures são reproduzíveis (script gera) e versionáveis (binário commit).

Estrutura: `~/okular/fixtures/pdfs/<feature>/<scenario>.pdf` + `<scenario>.expected.json`.

### Q4. Bug-driven test growth

Cada bug encontrado em produção vira fixture imediata. Não fechamos bug sem fixture que reproduza. O fixture vira parte do CI permanentemente.

### Q5. Performance budget explícito

Para cada feature, definir:

- Tempo target de save em PDF de N páginas.
- Tempo target de inspect em página de M objetos.
- Memória pico aceitável.

Acima do budget, falha de qualidade. Profile com `python -m cProfile`.

### Q6. Reversibilidade obrigatória

Toda mudança em sistema (plugin, helper runtime) tem backup com timestamp e comando de rollback documentado. Já faz parte do workflow `ricardo-change-changelog-dotfiles-backup`.

### Q7. Observability local opt-in

Logger estruturado em `~/.cache/okular-pdf-edit/edits.log` com cada operação aplicada. Útil para debugging por agentes futuros. Sem upload externo. Limpável pelo usuário.

### Q8. ADR para cada decisão arquitetural

Toda decisão maior (escolha de biblioteca, formato JSON, política de fallback) ficar em ADR (seção dedicada deste plano). Sem ADR, fica espaço para discussão religiosa.

---

## Trilhas de capacidade

Cada trilha tem prefixo (0, A-J) e itens internos (0.1, 0.2, A.1, A.2). Uma trilha pode estar em qualquer estado: **proposto / em andamento / parcial / concluído / pausado**. Trilhas progridem em paralelo.

---

### Trilha 0: Plataforma e infraestrutura de qualidade

**Objetivo:** dar suporte para todas as outras trilhas. Sem isso, agentes acumulam débito técnico.

**Estado:** parcial.

#### 0.1 Pacotificação do helper Python

Hoje `tools/okular-pdf-edit` é monolítico com ~2400 linhas. Migrar para pacote `tools/okular_pdf_edit_pkg/`:

```
okular_pdf_edit_pkg/
    __init__.py
    cli.py                   # main()
    inspect.py               # inspect_page + grouping + PyMuPDF refinement
    apply/
        __init__.py
        text_native.py       # editOriginalText
        text_move.py         # nativeMoveOnly
        shapes.py
        deletes.py
        visual_fallback.py
    fonts/                   # toda a Side Quest 1
        __init__.py
        embedding_rights.py
        extract.py
        match.py
        subset.py
        tounicode.py
        encode.py
        cache.py
        shaping.py           # Trilha B Side Quest 2
        cid.py
    reflow/                  # Side Quest 2
        knuth_plass.py
        line_break.py
        paragraph_engine.py
    pages/
        crop.py
        rotate.py
        merge_split.py
        watermark.py
        bates.py
    forms/                   # Side Quest 4
    redaction/               # Side Quest 3
    ocr/
    convert/
    util/
        pdf_state.py
        ctm.py
        json_schema.py
```

Critério de aceite 0.1:
- `python -m py_compile tools/okular_pdf_edit_pkg/**/*.py`: OK.
- Suite existente (47 testes) passa sem mudança de comportamento.
- Tempo de import < 200ms (validar com `python -X importtime`).

#### 0.2 Render Diff Test infrastructure

```
tools/okular_pdf_edit_pkg/qa/
    render_diff.py            # renderiza PDFs e compara pixels por tolerancia
    render_diff_test.py       # alias/entry point compatível com o nome da trilha
    csi_check.py              # invariantes de content stream: parse, q/Q balance
    fixture_runner.py         # decorator @with_render_diff para unittest
    pdf_assert.py             # asserts: text searchable, font embedded, page count, etc.
```

Comandos:
```bash
PYTHONPATH=tools python -m okular_pdf_edit_pkg.qa.render_diff before.pdf after.pdf --tolerance 0.001
PYTHONPATH=tools python -m okular_pdf_edit_pkg.qa.csi_check after.pdf
```

Integrar a `tools/test_okular_pdf_edit.py` como decorator `@with_render_diff`.

#### 0.3 Fixture matrix

Diretório `~/okular/fixtures/pdfs/` com subpastas por trilha:
```
fixtures/pdfs/
    overlays/
    objects/
        text-base14-tj.pdf
        text-base14-tj-array.pdf
        text-base14-quoted-operators.pdf
        text-charter-non-base14.pdf
        text-cidfont-times.pdf
        text-cjk-noto.pdf
        text-arabic-amiri.pdf
        text-cmr10-latex.pdf
        shapes-rectangle-re.pdf
        shapes-ellipse-bezier.pdf
        shapes-path-bezier-curves.pdf
        shapes-line-stroke.pdf
        images-jpeg.pdf
        images-png-transparency.pdf
        images-cmyk.pdf
        mixed-weasyprint-real.pdf
        mixed-word-real.pdf
        mixed-latex-real.pdf
    forms/
    redaction/
    ocr/
    accessibility/
    edge-cases/
        rotated-90.pdf
        cropbox-offset.pdf
        encrypted.pdf
        signed.pdf
        linearized.pdf
        very-large-50mb.pdf
```

Cada fixture com `<name>.expected.json` (saída de `inspect-page` esperada) e `<name>.scenario.md` (descrição do caso e do que valida).

#### 0.4 Benchmark infrastructure

```bash
python -m okular_pdf_edit_pkg.qa.bench inspect <pdf> --iterations 10
python -m okular_pdf_edit_pkg.qa.bench apply <pdf> --operations <ops.json>
```

Saída em CSV; baseline guardada em `fixtures/benchmarks/`. Detecção de regressão > 20% falha CI.

#### 0.5 Telemetria local opt-in

`~/.cache/okular-pdf-edit/edits.log` (jsonl). Cada linha: `{ts, command, page, op_type, ms, bytes_added, fallback_kind, error}`. Pode ser desligado com env `OKULAR_PDF_EDIT_TELEMETRY=0`.

#### 0.6 PdfEditEngine (camada de abstração)

O plano v1 propôs um `PdfEditEngine` C++ como interface entre UI e bibliotecas. Hoje a equivalência é o protocolo JSON helper ↔ C++. Documentar este protocolo como **API estável** com schema versionado:

```
docs/edit-protocol.md
docs/edit-protocol/v1.schema.json
docs/edit-protocol/v2.schema.json    # quando bumparmos
```

Schema validado em CI. Mudanças de schema → bump de versão; helpers e modelos negociam versão na primeira chamada.

#### 0.7 Observability dashboard

UI: novo painel `Editar > Diagnóstico` mostra:
- Operações pendentes com tipo e fallback escolhido.
- Última operação aplicada com tempo.
- Tamanho do cache de fontes/preview.
- Versão do helper e schema do protocolo.

Útil para debugging em campo.

---

### Trilha A: Edição de objetos

**Objetivo:** edição direta de elementos do PDF (texto, imagens, vetores, shading).

**Estado:** A.1 concluído; A.2.a-A.2.b concluídos (Side Quest 1 Fases A/B); A.3.1 tem entrega visível concluída; fallback visual automático para shapes originais complexos concluído; A.3.2 e A.3.4 entregues em 2026-09-12 para overlays e XObjects de imagem suportados; A.2.c-A.2.d e demais itens A.3-A.7 seguem abertos.

#### A.1 Texto e formas simples (CONCLUÍDO)

Incremento 2026-09-13: painel de tipografia funcional com fontes instaladas/variantes, 0,5–512 pt, estilos/cor, foco continuo e ajuste de altura. Estilos de importados persistem por remocao segura + texto incorporado ou fallback visual. Nao conclui spans ricos, metricas unificadas ou reflow (Trilha B).

✅ Texto Base14 inline edit  
✅ Move texto qualquer fonte (via Tm)  
✅ Delete texto/forma/imagem com índice seguro  
✅ Resize de retângulo `re` e elipse Bezier (kappa)  
✅ Re-estilo (cor stroke/fill, line width)  
✅ Resize visual de imagem  
✅ Conversão para overlay  
✅ Whiteout + crop raster como fallback universal  
✅ Fallback automático para mover shapes originais complexos quando o range nativo path→paint não é contíguo

#### A.2 Texto inline em qualquer fonte → Side Quest 1

Side Quest 1: pipeline subset/embedding com FontTools + fontconfig + HarfBuzz + CIDFont. Ver `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md`.

Sub-fases:
- **A.2.a (Side Quest 1 Fase A):** re-subset preservando glyph-set. Cobre ~60% dos casos reais. **Concluído em 2026-05-09.**
- **A.2.b (Side Quest 1 Fase B):** glifos novos via fontconfig matching. Cobre ~85%. **Concluído em 2026-05-09.**
- **A.2.c (Side Quest 1 Fase C):** HarfBuzz shaping + Type0/CIDFont. Cobre ~98%.
- **A.2.d (Side Quest 1 Fase D):** cache cross-edit, multi-BT, variable fonts.

Pré-requisito mínimo de Trilha B (Reflow): Side Quest 1 Fase A. Estado atual: Fases A/B concluídas; Fase C (HarfBuzz + Type0/CIDFont) continua necessária para reflow robusto em scripts complexos.

#### A.3 Imagens

Sub-itens em ordem de profundidade:

##### A.3.1 Substituição de imagem
Trocar uma imagem por outra do disco.

**Entrega visível concluída em 2026-05-08:** a UI expõe a ação `pdf_edit_replace_image` / "Substituir imagem" para a imagem selecionada. Para imagem original importada, o modelo serializa a remoção do `Do` original quando o helper consegue mirar o índice e adiciona uma nova operação `image` sobre o mesmo retângulo; para overlay de imagem, troca diretamente o caminho do arquivo. Esta entrega privilegia comportamento visível e persistente no Okular; a substituição nativa pura do XObject, preservando o `Do` e trocando somente `/Resources/XObject`, fica como refinamento posterior.

```
Operação: replaceOriginalImage
Inputs: page, sourceOperationIndex, newImagePath, fitMode (stretch | fit | crop)
Helper: extrai imageDict, cria novo XObject, atualiza /Resources/XObject, mantém Do operator
```

##### A.3.2 Recorte (crop) de imagem
Entregue em 2026-09-12: seleção visual por arraste, composição de recortes e undo/redo; clipping no helper preserva os pixels originais. O retângulo físico encolhe para a área selecionada, sem esticar. Imagens com clipping externo e imagens dentro de Form XObjects ficam fora deste incremento. Ver `docs/edit-protocol/image-editing.md`.

##### A.3.3 Ajustes (brightness, contrast, color)
Aplicar via `/SMask` ou via re-encoding. Para JPEG, decode → numpy → Pillow filter → re-encode. Para outros formatos, similar.

##### A.3.4 Rotacionar imagem
Entregue em 2026-09-12: botão de giro horário em passos de 90°, troca de dimensões físicas com ajuste uniforme aos limites da página, undo/redo, CTM aplicada apenas à invocação `Do` selecionada. XObject, máscaras e codestream JPEG preservados; ciclos salvar/reabrir/editar cobertos.

##### A.3.5 Substituir por imagem do clipboard (Ctrl+V)
Direto da clipboard Qt → temp file → `replaceOriginalImage`.

##### A.3.6 Extrair imagem
Salvar como PNG/JPEG. Já viável via `pikepdf.PdfImage.extract_to`. UI: botão `Extrair imagem...`.

#### A.4 Vetores (gráficos)

##### A.4.1 Edição de pontos de Bézier
Path arbitrário (não só rect/ellipse). UI: handles em cada vértice + control points para curvas. Como Illustrator/Inkscape.

Helper: novo `editOriginalPath` que aceita lista de novos `m`/`l`/`c` operators e substitui o range de path.

##### A.4.2 Boolean operations (union, subtract, intersect, exclude)
Aplicar a múltiplos paths selecionados. Implementar em Python via `shapely` (geometria 2D) → reconverter para `m`/`l`/`c` operators.

##### A.4.3 Conversão texto ↔ path
"Outline text" — converte glifos em paths para preservar visual sem fonte. Usa fontTools para extrair glyph outlines como Bézier; emite como path ops no stream.

##### A.4.4 Adição de path arbitrário
Tool `Path` desenha free com handles editáveis pós-criação.

##### A.4.5 Gradientes / shading patterns
Operadores `sh`. Rare, mas Acrobat suporta. Editar tipo (axial/radial) e cores via UI.

##### A.4.6 Patterns (tiling)
Patterns repetitivos. Suporte mínimo: ler e preservar; edição = futuro.

#### A.5 Effects (sombra, glow, blur)
Implementáveis como Form XObject overlays. Usuário marca um objeto, aplica "sombra"; helper insere Form XObject com transparency group simulando sombra antes do objeto.

#### A.6 Cores e ICC profile
Hoje ignoramos ICC. Acrobat permite assignment/conversion. Fora de escopo do não-objetivo (PDF/X print) mas suporte básico (display sRGB conversion) entra aqui.

---

### Trilha B: Reflow de texto

**Objetivo:** editar um parágrafo e ele se requebrar respeitando largura, fonte, métricas. Acrobat e Foxit têm. Open source não tem pronto. Vamos construir.

**Estado:** proposto. Side Quest 2 dedicada.

#### B.1 Side Quest 2: Engine de reflow

Documentação dedicada: a criar `PDF_EDITING_SIDEQUEST_TEXT_REFLOW_ENGINE.md`.

Componentes:

##### B.1.a HarfBuzz wrapper para shaping
Já antecipado em Side Quest 1 Fase C. Compartilhado.

##### B.1.b Knuth-Plass line breaking
Algoritmo TeX clássico para line breaking ótimo. ~500-800 linhas Python. Inputs:
- Lista de "boxes" (palavras com largura), "glues" (espaços flexíveis), "penalties" (hyphens preferred breaks).
- Largura alvo da linha.
- Saída: lista de quebras ótimas minimizando "badness".

Justification: minimiza variância de glue stretch entre linhas.

##### B.1.c Hyphenation
Patterns Liang-Knuth (TeX). Bibliotecas Python: `pyphen`. Multilíngue.

##### B.1.d Paragraph engine
Compõe shaping + line break + hyphenation + métricas (ascent/descent/leading) → sequência de operações PDF que renderiza o parágrafo.

##### B.1.e Persistir como overlay editável OU como rebake nativo
Duas saídas:
1. **Overlay**: parágrafo vira overlay novo, fonte original embutida via subset, byte-stream original do parágrafo apagado. Recuperável: usuário pode reeditar.
2. **Native rebake**: rewrite total do BT...ET range com novo conteúdo. Mais arriscado, mais fiel.

Decisão por fixture: testar os dois e escolher por fidelidade visual.

##### B.1.f UI inline para reflow
QTextEdit-like que mostra o parágrafo no preview com fonte embutida (Side Quest 1) e re-renderiza ao digitar. Live wrap.

##### B.1.g Detecção de parágrafo
Hoje agrupamos por linha. Para reflow precisamos agrupar por parágrafo. Usar PyMuPDF `page.get_text("blocks")` ou heurística: linhas consecutivas, primeira linha com indent ou linha após gap vertical maior, mesma fonte/tamanho.

#### B.2 UX de edição de parágrafo

- Duplo-clique em parágrafo importado abre editor inline com texto compositado (não texto desencodificado byte-a-byte).
- Largura do editor = largura visual do parágrafo. Re-wrap em tempo real.
- Salvar (Apply) → helper recebe novo texto + métricas → roda Knuth-Plass → emite operações.

#### B.3 Reflow cross-page

Acrobat permite parágrafos fluindo entre páginas. Caso raro mas existe. Fica para depois de B.1-B.2 estáveis.

#### B.4 Tabelas

Tabelas em PDF são geralmente um conjunto de linhas/retângulos + cells de texto. Detectar célula como "block of text bounded by lines" + permitir edição célula a célula com reflow interno. Subprojeto sério; adiar para depois de B.1.

---

### Trilha C: Operações de página

**Objetivo:** tudo que opera na página como unidade.

**Estado:** parcial (organize concluído).

#### C.1 Organize (CONCLUÍDO)
✅ Dashboard com miniaturas, drag-and-drop, multi-select, inserir/extrair/remover.

#### C.2 Crop persistente
Hoje Okular tem View > Trim margins. Faltam:
- Crop persistente que salva no PDF (`/CropBox`).
- Crop por seleção retangular interativa.
- Crop diferente para par/ímpar (livros).
- Auto-crop por whitespace detection.

```
Helper: tools/okular_pdf_edit_pkg/pages/crop.py
Operação: setPageCropBox
```

#### C.3 Rotate persistente
Hoje View > Rotate é apenas display. Acrobat permite salvar rotação com `/Rotate` no PDF.

#### C.4 Headers / footers / numeração
Adicionar texto/imagem em todas as páginas (ou range) em posições padronizadas. Suporte a placeholders: `<page>`, `<total>`, `<filename>`, `<date>`.

```
UI: Editar > Inserir > Cabeçalho/Rodapé...
```

#### C.5 Bates numbering
Numeração legal/contábil sequencial: `PROC-2026-000001` em cada página. Subitem dos C.4 mas com padrão fixo.

#### C.6 Watermarks
Texto ou imagem sobre/sob conteúdo. Underlay vs overlay. Opacidade. Repetir em todas as páginas.

#### C.7 Merge / Split
- Merge: importar múltiplos PDFs em ordem, controlar inserção (antes/depois página X).
- Split: extrair range para novo arquivo. Por marcadores, por número de páginas, por bookmark.

#### C.8 PDF de imagens (criar PDF a partir de scans)
JPEG/PNG → PDF. Útil para digitalização. Aproveitar `img2pdf` (já dependência via ocrmypdf).

#### C.9 Páginas em branco / inserir página
Adicionar página em branco com tamanho/orientação configuráveis.

---

### Trilha D: Formulários

**Objetivo:** detecção, edição, criação, preenchimento de AcroForms.

**Estado:** proposto. Trilha grande; Side Quest 4 dedicada.

#### D.1 Detecção de campos existentes
Ler `/AcroForm` do PDF; mapear campos para overlays editáveis na sessão.

#### D.2 Edição de campos
- Renomear, mover, redimensionar, editar default value.
- Mudar tipo (text → checkbox → dropdown).
- Validar regras (numeric only, regex pattern).

#### D.3 Criação de campos
Tools no `pdfEditToolBar`: Text Field, Checkbox, Radio, Dropdown, List, Button, Signature.

#### D.4 Tipos suportados
- Text (single/multi-line)
- Checkbox
- Radio button group
- Combo box (dropdown)
- List box
- Push button (com action)
- Signature field

#### D.5 Actions JavaScript
Suporte limitado a actions PDF (`/A`):
- `OpenAction`, `Submit`, `Reset`, `Print`.
- JavaScript: validate, calculate, format. Sandboxed (sem network, sem filesystem). Engine: `qjs` (QuickJS) ou `mujs`. Decisão em ADR.

#### D.6 Submit / import de dados
- Import: FDF, XFDF, CSV.
- Export: FDF, XFDF, CSV.

#### D.7 Form data binding
"Smart fill" via AI: `~/Documentos/curriculum.json` preenche campos de form de candidatura automaticamente. Trilha H integra.

---

### Trilha E: Comments e colaboração

**Objetivo:** anotações ricas, threads de revisão, compare, import/export.

**Estado:** parcial. Okular tem anotações nativas; falta enriquecer.

#### E.1 Annotation types completos
- Highlight, underline, strikeout, squiggly (já temos).
- Sticky note (text annotation).
- Free text com formatação.
- Stamp (Approved, Confidential, Custom).
- Shape (rectangle, circle, polygon, polyline).
- Link (URI, GoTo, Named).
- File attachment.

#### E.2 Reply threads
Cada anotação pode ter sequence de replies. Já parte do PDF spec; UI precisa expor.

#### E.3 Resolve workflow
Marcar reviews como `accepted`, `rejected`, `cancelled`, `completed`. Estados padrão Acrobat.

#### E.4 Author + timestamp + status
Atribuir autoria a anotações; mostrar histórico.

#### E.5 Side Quest 5: Compare documents
Documento dedicado a criar: `PDF_EDITING_SIDEQUEST_COMPARE_DOCUMENTS.md`.

Diff visual entre versões:
- Side-by-side com highlight de mudanças.
- Sumário textual ("Page 3: parágrafo 2 alterado, 12 caracteres adicionados").
- Algoritmo: extrair texto + posições de cada PDF → diff (myers ou patience) → renderizar overlay com cores.

#### E.6 Import/Export FDF/XFDF
Padrão Adobe. Permite enviar review por email, importar de volta.

#### E.7 Markup digest
Sumário de comentários em texto/HTML para print/share.

---

### Trilha F: Redaction e segurança

**Objetivo:** redaction sanitizante real + segurança documental completa.

**Estado:** parcial (overlay visual de redaction existe; sanitização real não).

#### F.1 Side Quest 3: Redaction real

Documento dedicado a criar: `PDF_EDITING_SIDEQUEST_REAL_REDACTION.md`.

Princípios:
- Conteúdo coberto sai do content stream (operadores Tj/Do removidos).
- Glifos correspondentes saem do CMap (se único uso).
- ToUnicode CMap atualizado.
- Imagens redactadas: pixel-level overpaint OU substituição do XObject por máscara preta.
- XMP metadados varridos.
- Anexos (`/EmbeddedFiles`) checados.
- JavaScript embutido detectado.
- Hidden text (off-page, hidden behind opaque object) considerado.
- Verificação dual: Poppler + mupdf devem renderizar idêntico (preto).
- pdftotext NÃO acha o conteúdo redactado.

#### F.2 Search & redact
"Encontrar todas ocorrências de 'CPF: ...' e marcar para redaction". Aplica em batch.

#### F.3 Pattern-based redaction
Regex para padrões comuns (CPF, CNPJ, RG, email, telefone, IBAN, SSN, IP). UI: dropdown de patterns.

#### F.4 Metadata sanitize
Botão "Sanitizar documento": remove autor, produtor, criação date, GPS EXIF de imagens, comentários ocultos, JavaScript, anexos.

#### F.5 Encryption
Criptografar PDF com senha. Hoje Okular abre PDFs cifrados; falta criar/recriar com criptografia.

- AES-256 padrão.
- Password-based (user + owner).
- Permissions (print, copy, modify, etc.).

#### F.6 Digital signatures (criar e validar)
- Criar campo de assinatura.
- Assinar com cert local (`~/.pki`, KWallet, hardware token via PKCS#11).
- Validar cadeia de certificados.
- "Certify document" (Adobe Pro feature): primeira assinatura que tranca permissões.
- Trusted Identities List (TIL) gerenciamento.

#### F.7 Permissions audit
Visualizar permissões do PDF. Apontar conflitos (PDF cifrado mas com print=allow, etc.).

---

### Trilha G: OCR e acessibilidade

**Objetivo:** scans viram texto editável; PDFs ficam acessíveis (PDF/UA).

**Estado:** G.1 entregue (UI + helper); G.2-G.7 abertos.

#### G.1 OCR como first-class (não fallback) ✅ CONCLUÍDO 2026-05-10
Entregue: ação `pdf_edit_ocr_recognize` em `Tools > Reconhecer texto (OCR)…` abre `PdfOcrDialog` (range página atual / todas / "1-3,5"; idiomas multi-checkbox carregados de `tesseract --list-langs`; deskew, clean, force/skip-text, optimize 0-3, output PDF/PDF/A). UI dispara `okular-pdf-edit recognize-text` via `QProcess`; o helper roda `ocrmypdf` em uma cópia obrigatoriamente distinta do original (constraint AT3). Tessdata `grc`/`lat` instalados via pacman; round-trip Latin/Greek validado em `tools/test_okular_pdf_edit_ocr.py`.

#### G.2 Layout-aware OCR
Detectar colunas, ordem de leitura. ocrmypdf + tesseract fazem com flag `--clean --deskew`. Validar.

#### G.3 OCR multilíngue
Auto-detect idioma. Usar `cld3` ou heurística por unicode range.

#### G.4 Tagging (PDF/UA)
Estrutura lógica do documento (`/StructTreeRoot`). Cada parágrafo é `<P>`, header é `<H1>`, etc. Acrobat tem "Autotag"; nós usamos AI (Trilha H) para sugerir tags.

#### G.5 Reading order
Ordem de leitura para screen readers. Edge: tabelas, sidebars. UI: drag-and-drop dos blocos numerados na ordem desejada.

#### G.6 Alt text
Para cada imagem, atribuir alt text. UI: ao clicar imagem em modo accessibility, prompt para descrição. AI pode sugerir.

#### G.7 Reflow view (responsive PDF)
"Liquid Mode" da Adobe: re-render como HTML responsivo. Implementação: extrai estrutura (G.4) e re-render via Qt WebEngine ou QTextDocument. Subprojeto.

---

### Trilha H: Assistente de IA

**Objetivo:** IA como cidadão de primeira classe da edição. Não como "extra".

**Estado:** parcial (chat OpenAI/Gemini existe; Anthropic planejado).

#### H.1 Chat sobre o documento (CONCLUÍDO PARCIAL)
✅ Resumo, Q&A com contexto do PDF.
🔲 Anthropic Claude.
🔲 Local via Ollama / LM Studio.

#### H.2 Edit with AI
Selecionar texto, clicar "Edit with AI > Translate to Portuguese / Rephrase / Make formal / Fix grammar". Substitui inline (via Trilha A.2 ou B reflow).

#### H.3 Smart redaction
"Find PII": IA varre documento e sugere redaction de CPF, telefones, endereços, nomes. Usuário revê e aprova.

#### H.4 Auto-summarize
Resumir documento ou seleção. Já parcial.

#### H.5 Extract structured data
"Extract table on page 3 as JSON". IA + heurística de layout.

#### H.6 Generate metadata
Sugerir título, autor, palavras-chave a partir do conteúdo.

#### H.7 Auto-tag (accessibility)
Sugerir tags PDF/UA com base na análise do conteúdo. Trilha G.4 integra.

#### H.8 Auto-fill formulários (Trilha D.7)

#### H.9 Compose new content
"Adicionar parágrafo de conclusão sobre X" → IA gera + insere no fim. Combina com Trilha B.

#### H.10 Provider abstraction
Interface unificada: OpenAI, Anthropic, Gemini, Ollama, LM Studio. Configuração em `~/.config/okular-ai-apisrc`. Cada feature pode escolher provedor (latency vs quality).

---

### Trilha I: Conversão e batch

**Objetivo:** PDF↔outros formatos; operações em lote.

**Estado:** proposto.

#### I.1 PDF → texto / HTML
Já existe via `pdftotext`. Wrap como UI feature.

#### I.2 PDF → DOCX / ODT
Opções:
- Via libreoffice headless: `libreoffice --headless --convert-to docx`. Layout decente.
- Direto: helper Python com python-docx, mapping bbox → tabela/parágrafo. Maior fidelidade possível mas mais código.

#### I.3 PDF → XLSX (table extract)
`camelot-py` ou `tabula-py` ou IA via Trilha H.5.

#### I.4 Outras direções
- PDF → Markdown (via texto + heurística headers).
- PDF → JSON (estrutura semântica).
- DOCX → PDF (via libreoffice).

#### I.5 Batch mode
Aplicar uma sequência de operações a múltiplos PDFs:
```
okular-pdf-edit batch --operations actions.json --input "/home/r/scans/*.pdf" --output "/home/r/processed/"
```

UI: `Editar > Batch...` com pipeline visual. Útil para "OCR + sanitize + watermark + save" em 100 PDFs.

---

### Trilha J: Performance e otimização

**Objetivo:** PDFs grandes, muitas edições, save rápido.

**Estado:** proposto.

#### J.1 Incremental update
PDF spec permite "incremental update": appendar trailer + xref ao fim. Acrobat usa para preservar histórico, signatures, anotações progressivas. Implementar:
- Helper detecta se PDF tem signatures que requerem incremental save.
- Save: appenda em vez de reescrever.
- Diff: nova xref aponta apenas objetos modificados.

#### J.2 Linearization
"Fast Web View". Reorganiza PDF para streaming. Útil para upload/share. `qpdf --linearize`.

#### J.3 Compression
`qpdf --object-streams=generate --compress-streams=y --recompress-flate=y`. Botão "Reduce file size".

#### J.4 Image downsampling
DPI > 300 desnecessário para tela. Helper detecta e oferece downsample. Per-image control.

#### J.5 Cache de inspeção
Inspecionar página é caro (parse content stream + render preview). Cachear por (PDF mtime, page number). Invalidar em save.

#### J.6 Multithreaded helper
Hoje helper é single-thread Python. Para PDF de 500 páginas, paralelizar inspect por página.

#### J.7 Profile-guided save
Detectar gargalo do save em PDFs grandes; otimizar caminho mais quente.

---

## Side Quests indexadas

Side Quests são subprojetos que requerem documento próprio detalhado. Cada uma é referida por uma ou mais trilhas.

| Quest | Trilhas | Status | Documento |
|---|---|---|---|
| **SQ1: Subset/embedding de fontes** | A.2, B.1.a parcial, F.1 indireta | Fase A concluída; B-D propostas | `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md` |
| **SQ2: Engine de reflow** | B.1, B.2 | proposto, plano a criar | `PDF_EDITING_SIDEQUEST_TEXT_REFLOW_ENGINE.md` (a criar) |
| **SQ3: Redaction sanitizante real** | F.1 | proposto, plano a criar | `PDF_EDITING_SIDEQUEST_REAL_REDACTION.md` (a criar) |
| **SQ4: Form engine** | D | proposto, plano a criar | `PDF_EDITING_SIDEQUEST_FORM_ENGINE.md` (a criar) |
| **SQ5: Compare documents** | E.5 | proposto, plano a criar | `PDF_EDITING_SIDEQUEST_COMPARE_DOCUMENTS.md` (a criar) |

Side Quests futuras possíveis:
- **SQ6: Vector path editor** (Trilha A.4)
- **SQ7: Accessibility tagging engine** (Trilha G.4)
- **SQ8: PDF/A conformance** (caso a demanda apareça)

---

## Dashboard de progresso

Tabela viva. Agentes atualizam ao mexer em cada item. Não é exaustiva; é sentinel.

### Trilha 0 — Plataforma

| Item | Estado | Evidência |
|---|---|---|
| 0.1 Pacotificação helper | concluído | `tools/okular_pdf_edit_pkg/` (~30 módulos); thin shim em `tools/okular-pdf-edit`; `tools/migrate_okular_pdf_edit_to_package.py` reproduzível; `tools/qa_check_package_imports.py` valida resolução de nomes; cold import 119ms (target < 200ms); 47/47 testes Python OK; 17/17 C++ OK |
| 0.2 Render Diff Test | concluído | `tools/okular_pdf_edit_pkg/qa/render_diff.py`, `csi_check.py`, `fixture_runner.py`, `pdf_assert.py`, alias `render_diff_test.py`; `@with_render_diff` integrado a `tools/test_okular_pdf_edit.py`; RDT positivo/negativo e CSI/asserts cobertos pela suite Python |
| 0.3 Fixture matrix | concluído | `fixtures/pdfs/` com 28 fixtures leves versionados, `.expected.json` gerados por `inspect-page`, `.scenario.md` por caso; `very-large-50mb` fica gerado sob demanda para evitar bloat de Git; validação `fixture_matrix validate` OK |
| 0.4 Benchmark | concluído | `tools/okular_pdf_edit_pkg/qa/bench.py`; CLI `python -m okular_pdf_edit_pkg.qa.bench inspect/apply`; baseline inicial em `fixtures/benchmarks/pdf-edit-baseline.csv`; guard de regressão > 20% OK com 5 iterações |
| 0.5 Telemetria local | concluído | `tools/okular_pdf_edit_pkg/telemetry.py`; JSONL local em `~/.cache/okular-pdf-edit/edits.log` quando `OKULAR_PDF_EDIT_TELEMETRY=1`; sem path/conteúdo textual do PDF |
| 0.6 Edit protocol docs | concluído | `docs/edit-protocol.md`, `docs/edit-protocol/v1.schema.json`, `tools/okular_pdf_edit_pkg/protocol.py`; helper anuncia `info` com versão/schema |
| 0.7 Diagnóstico UI | concluído | ação `pdf_edit_diagnostics` / painel "Diagnóstico de edição" na barra `Editar PDF`, mostrando operações pendentes, fallback, helper/schema, cache e última telemetria local |

### Trilha A — Edição de objetos

| Item | Estado | Evidência |
|---|---|---|
| A.1 Texto/forma simples | concluído | changelog 2026-05-08; em 2026-05-09 o modelo passou a cair automaticamente em `visualOriginalObject` ao mover shape original complexo sem range path→paint contíguo |
| A.2.a Re-subset preservando | concluído | `tools/okular_pdf_edit_pkg/fonts/{embedding_rights,extract,subset,tounicode,cache,install,encode}.py`; `editOriginalTextRebake`; `tools/test_font_subset_embedding.py`; `pdfeditmodeltest` |
| A.2.b Glifos novos via fontconfig | proposto | SQ1 Fase B |
| A.2.c HarfBuzz + CIDFont | proposto | SQ1 Fase C |
| A.2.d Cache cross-edit | proposto | SQ1 Fase D |
| A.3.1 Substituição de imagem | concluído (entrega visível) | UI `Substituir imagem`; delete original + overlay preservando retângulo; XObject nativo puro ainda é refinamento |
| A.3.2 Crop de imagem | concluído no escopo suportado | Recorte visual; clipping sem reamostragem; importados com clipping externo/Form XObjects fora do escopo |
| A.3.3 Ajustes de imagem | proposto | — |
| A.3.4 Rotacionar imagem | concluído no escopo suportado | Passos de 90°, CTM por ocorrência, transparência e undo/redo |
| A.3.5 Substituir do clipboard | proposto | — |
| A.3.6 Extrair imagem | proposto | — |
| A.4.1 Edição de pontos Bézier | proposto | — |
| A.4.2 Boolean ops | proposto | — |
| A.4.3 Texto ↔ path | proposto | — |
| A.4.4 Path arbitrário | proposto | — |
| A.4.5 Gradientes | proposto | — |
| A.4.6 Patterns | proposto | — |
| A.5 Effects | proposto | — |
| A.6 Cores ICC | proposto | — |

### Trilha B — Reflow

| Item | Estado | Evidência |
|---|---|---|
| B.1 Engine reflow (SQ2) | proposto | a criar |
| B.2 UX edição parágrafo | proposto | depende B.1 |
| B.3 Cross-page reflow | proposto | — |
| B.4 Tabelas | proposto | subprojeto |

### Trilha C — Páginas

| Item | Estado | Evidência |
|---|---|---|
| C.1 Organize | concluído | dashboard funcional |
| C.2 Crop persistente | proposto | só View > Trim existe |
| C.3 Rotate persistente | proposto | só View > Rotate existe |
| C.4 Headers/footers | proposto | — |
| C.5 Bates numbering | proposto | — |
| C.6 Watermarks | proposto | — |
| C.7 Merge/split | proposto | — |
| C.8 PDF de imagens | proposto | — |
| C.9 Inserir página em branco | proposto | — |

### Trilha D — Formulários (SQ4)

| Item | Estado |
|---|---|
| D.1 Detecção | proposto |
| D.2 Edição | proposto |
| D.3 Criação | proposto |
| D.4 Tipos | proposto |
| D.5 JavaScript actions | proposto |
| D.6 Submit/import | proposto |
| D.7 AI fill | proposto |

### Trilha E — Comments

| Item | Estado |
|---|---|
| E.1 Annotation types | parcial |
| E.2 Reply threads | proposto |
| E.3 Resolve workflow | proposto |
| E.4 Author + status | proposto |
| E.5 Compare (SQ5) | proposto |
| E.6 FDF/XFDF | proposto |
| E.7 Markup digest | proposto |

### Trilha F — Redaction & segurança

| Item | Estado |
|---|---|
| F.1 Redaction real (SQ3) | proposto |
| F.2 Search & redact | proposto |
| F.3 Pattern-based | proposto |
| F.4 Metadata sanitize | proposto |
| F.5 Encryption | proposto |
| F.6 Digital signatures | proposto |
| F.7 Permissions audit | proposto |

### Trilha G — OCR & accessibility

| Item | Estado |
|---|---|
| G.1 OCR first-class | concluído (2026-05-10) |
| G.2 Layout-aware OCR | proposto |
| G.3 Multilíngue | proposto |
| G.4 Tagging PDF/UA | proposto |
| G.5 Reading order | proposto |
| G.6 Alt text | proposto |
| G.7 Reflow view (Liquid) | proposto |

### Trilha H — IA

| Item | Estado |
|---|---|
| H.1 Chat | parcial (OpenAI, Gemini OK; Claude planejado) |
| H.2 Edit with AI | proposto |
| H.3 Smart redaction | proposto |
| H.4 Summarize | parcial |
| H.5 Extract data | proposto |
| H.6 Generate metadata | proposto |
| H.7 Auto-tag | proposto |
| H.8 Auto-fill | proposto |
| H.9 Compose | proposto |
| H.10 Provider abstraction | parcial |

### Trilha I — Convert & batch

| Item | Estado |
|---|---|
| I.1 → texto/HTML | parcial (pdftotext) |
| I.2 → DOCX | proposto |
| I.3 → XLSX | proposto |
| I.4 Outras | proposto |
| I.5 Batch | proposto |

### Trilha J — Performance

| Item | Estado |
|---|---|
| J.1 Incremental update | proposto |
| J.2 Linearization | proposto |
| J.3 Compression | proposto |
| J.4 Image downsample | proposto |
| J.5 Cache de inspeção | proposto |
| J.6 Multithreaded helper | proposto |
| J.7 Profile-guided save | proposto |

---

## Definition of Done

Para cada item de trilha, "concluído" significa **todos** os abaixo verdadeiros:

1. **Funcional**: implementação cobre o cenário declarado e fixtures associadas.
2. **Testado**: 
   - Suite Python local 100% verde.
   - `pdfeditmodeltest` 100% verde.
   - Render Diff Test passa para cada fixture afetada (Q1).
   - CSI check passa (Q2).
3. **Performance**: dentro do budget declarado para o item (Q5).
4. **UX**: feedback visual para usuário se a operação demora > 200ms; mensagens de erro claras para fallbacks.
5. **Documentado**: 
   - Entrada no `OKULAR_AI_TRANSLATION_CHANGELOG.md`.
   - Atualização do dashboard de progresso neste plano.
   - Se introduziu novo conceito, ADR adicionado.
6. **Backup**: plugin/helper em sistema com backup timestamped, comando de rollback registrado em `~/SYSTEM_CHANGELOG.md`.
7. **Git**: commits no repo do projeto + dotfiles (helper runtime), pushed.
8. **Não regressão**: fixtures pré-existentes continuam passando; render diff em features não tocadas é < 0.001.
9. **Observable**: operação aparece no log telemetria local quando habilitado (Q7).

Item começa "em andamento" assim que primeiro commit, "concluído" quando os 9 acima check.

---

## Architecture Decision Records (ADRs)

ADRs documentam decisões maiores. Cada ADR é imutável depois de aceito; mudanças vêm como novo ADR que supersede.

### ADR-001: Helper Python como engine de mutação

**Status:** Aceito (decisão tomada de fato em 2026-05-06).

**Contexto:** o plano v1 propôs PoDoFo como engine C++. A experiência prática mostrou que pikepdf + ecossistema Python é uma ordem de magnitude mais produtivo.

**Decisão:** mutações ao PDF passam por helper Python (`tools/okular_pdf_edit_pkg/`). C++ apenas lê (Poppler) e gera comandos JSON.

**Consequências:** 
- + Velocidade de desenvolvimento.
- + Manutenibilidade (ecossistema Python ativo).
- + Agentes de IA podem invocar helper standalone.
- − Dependência runtime de Python e libs (pikepdf, fontTools, etc.). Mitigação: instaladas via pacman/AUR padrão.
- − Crossing process boundary tem custo de IPC. Mitigação: chamadas em batch.

**Alternativas consideradas:** PoDoFo (descartado: API instável, ergonomia ruim para edição); QPDF C++ direto (descartado: API muito baixo nível).

### ADR-002: pikepdf preferido sobre PyMuPDF para mutação

**Status:** Aceito.

**Contexto:** PyMuPDF (MuPDF) tem API potente, mas é AGPL. O fork é GPL.

**Decisão:** mutações via pikepdf (BSD/MPL). PyMuPDF apenas como assistente leitor (extract text, layout detection, OCR layer detection) onde sua qualidade é superior, mas nunca como mutator que distribuiríamos.

**Consequências:**
- + Licença consistente (GPL-friendly).
- − pikepdf tem menos açúcar (sem inserção fácil de texto, etc.). Mitigação: helpers próprios.
- + PyMuPDF disponível como leitor opcional para tasks específicas (Side Quest 1 já usa).

### ADR-003: Native edits sobre visual fallback quando viável

**Status:** Aceito.

**Contexto:** ao mover/editar texto importado, há dois caminhos: reescrever content stream (preserva selecionabilidade) ou whiteout + crop raster (mais simples mas perde selecionabilidade).

**Decisão:** preferir native sempre que helper consiga garantir invariante. Cair em fallback visual com mensagem de log explícita quando native não é seguro.

**Consequências:** UX consistente; texto editado continua editável e pesquisável.

### ADR-004: PDF original imutável até save

**Status:** Aceito.

**Contexto:** durante edição, qual a fonte de verdade? Modelo C++ (memória) ou PDF em disco?

**Decisão:** modelo C++ é canônico durante a sessão; disco só atualiza no `Salvar`. `basePdf` (cópia) usado pelo helper para reconstruir.

**Consequências:** undo barato; cancelamento sem efeito colateral; signatures/forms preservados até decisão consciente do usuário.

### ADR-005: Cache de subsetting é entregável

**Status:** Aceito (parte de SQ1).

**Contexto:** subset de fonte CJK leva 1-2s. Sem cache, save acumulando edições vira inviável.

**Decisão:** cache de subsets de fonte em `~/.cache/okular-pdf-edit/fonts/` parte do escopo de SQ1 Fase A, não otimização posterior.

### ADR-006: Render Diff Test como sentinel automático

**Status:** Aceito.

**Contexto:** edição PDF é cheia de regressões sutis (CTM herdada, baseline, encoding). Tests unitários só pegam parte.

**Decisão:** RDT integrado a CI (Trilha 0.2). Toda mudança que afeta saída gera comparação visual contra baseline.

**Consequências:** custo de CI maior; qualidade de produto maior. Trade-off aceito.

### ADR-007: Identity-H para CIDFont reembutindo

**Status:** Aceito (parte de SQ1 Fase C).

**Contexto:** CIDFont em Type0 pode usar `/Identity-H`, `/Identity-V` ou CMap nominal.

**Decisão:** ao reembutir CIDFont editado, usar `/Identity-H` (mais simples, suportado por todos os viewers).

### ADR-008: AI provider abstraction unificada

**Status:** Aceito (parcialmente).

**Contexto:** OpenAI, Anthropic, Gemini têm APIs diferentes. Adicionar features de IA em cada lugar duplica código.

**Decisão:** interface `AiProvider` em C++ encapsula. Cada feature de IA chama via abstração. Configuração em `~/.config/okular-ai-apisrc`.

**Próximo passo:** implementar Anthropic provider (atualmente missing).

### ADR-009: Não fazer redaction com PyMuPDF

**Status:** Aceito.

**Contexto:** PyMuPDF tem `page.add_redact_annot` + `apply_redactions` que apaga conteúdo. Tentador usar.

**Decisão:** redaction (SQ3) implementada com pikepdf + fontTools próprios. Razão: licença AGPL e auditabilidade do nosso pipeline (queremos saber exatamente o que removemos; black box AGPL não permite garantir).

### ADR-010: Schema do edit protocol versionado

**Status:** Aceito (Trilha 0.6).

**Contexto:** helper e modelo C++ se comunicam via JSON. Mudanças quebram compat.

**Decisão:** schema versionado (`v1`, `v2`, ...). Helper anuncia versões suportadas; modelo escolhe. Bump na primeira incompatibilidade.

**Entrega 2026-05-08:** `docs/edit-protocol.md` documenta o envelope e as operações v1; `docs/edit-protocol/v1.schema.json` fixa validação ampla; `okular-pdf-edit info` anuncia `helperVersion`, `protocol.currentVersion` e schemas disponíveis.

### ADR-011: Reflow nativo, não delegado a libreoffice

**Status:** Aceito (define direção da SQ2).

**Contexto:** uma alternativa para "reflow" é converter PDF→ODT via libreoffice headless, editar, converter de volta. É como funciona o "Edit PDF" do LibreOffice Draw.

**Decisão:** não. Round-trip libreoffice quebra layout, perde fontes, troca por substitutos. Construímos engine próprio (Knuth-Plass + HarfBuzz) com fidelidade ao PDF original.

**Consequências:** projeto maior; resultado superior; controle total.


### ADR-012: Transformações de imagem preservando o XObject (2026-09-12)

- Recorte é clipping, não remoção de pixels. Giro é CTM por ocorrência, não rasterização de página ou substituição pela miniatura de inspeção.
- `imageCrop` é normalizado na fonte antes de `rotation`; `rect` é a caixa visual final. `/OkularImageEdit` delimita o wrapper reconhecível de clipping/CTM para inspeção e reedição após salvar.
- Clipping externo arbitrário é recusado; invocações dentro de Form XObjects ainda não são importadas. O helper preserva alpha por `/SMask` nos overlays.
- Após aplicar mutações em objetos importados, o PDF salvo passa a ser nova base e os objetos são reimportados. A sessão anterior, incluindo overlays, é consolidada; seu undo não atravessa essa fronteira. Isso evita usar índices novos contra o backup antigo e perder alterações já salvas.
- Validação: referências independentes ReportLab/Pillow, RDT, CSI, texto pesquisável, rotação de página/CropBox, máscaras, JPEG, recursos compartilhados, recusa atômica e testes de sessão C++.

---

## Não-objetivos e armadilhas conhecidas

### Não-objetivos (re-statement)

Listados na seção [North Star](#north-star-e-não-objetivos). Resumo:
- Sem cloud para core features.
- Sem PDF/X print production.
- Sem 3D ou Rich Media.
- Sem telemetria remota.
- Sem replicar Adobe Sign / Adobe Stock / Adobe Express.

### Armadilhas conhecidas

Cada armadilha veio de uma tentativa real (de plano v1, ChatGPT externos, Codex sessions ou implementações anteriores). Documentadas para que agentes futuros não repitam.

#### AT1. "Substituir página por PDF temporário"
Plano original sugeriu helper devolver "PDF temp com fonte embutida" e Okular substituir página. **Não fazer.** Substituir página quebra: cross-references; AcroForm; bookmarks; outlines; named destinations; signatures; OCG. **Sempre modificar in-place.**

#### AT2. "PoDoFo é a melhor candidata C++"
Plano v1 disse isso. Na prática nunca aconteceu; helper Python ganhou. ADR-001.

#### AT3. "OCR pode escrever no PDF original"
OCR cria layer de texto que fica visível como objetos editáveis. **Não escrever no PDF original.** OCR vai em cópia temporária; usuário decide se mantém.

#### AT4. "Whiteout é redaction"
Plano original chamou de "tarja visual" que cobre. **Isso não é redaction**. Texto coberto por whiteout continua extraível por `pdftotext`. Redaction real (SQ3) apaga.

#### AT5. "Reflow é impossível em open source"
Sentimento herdado do plano v1. Falso. Knuth-Plass + HarfBuzz + fontTools = reflow real. SQ2.

#### AT6. "PDF/A garante editabilidade"
PDF/A é arquivo, não editável. Editar PDF/A o desconforma do padrão. UI deve avisar.

#### AT7. "Encoding de texto em PDF é UTF-8"
**Não.** Simple fonts: 1-byte WinAnsi/MacRoman/Differences. CIDFont: 2-byte CID (Identity-H). Nunca UTF-8 direto no stream.

#### AT8. "fontTools subset preserva tudo"
**Não.** Default remove hinting, name table info, layout features pouco usadas. Configurar opts explicitamente. SQ1 A.4.

#### AT9. "pdftoppm a 96 DPI é OK para preview de edição"
Em zoom > 200% no Okular, fica pixelado. Re-render adaptativo no zoom atual (Trilha 0.4).

#### AT10. "qpdf --decrypt limpa PDFs cifrados"
Decrypt remove a criptografia mas não invalida assinaturas. Assinatura digital na verdade abrange a criptografia. Decrypt = invalida assinatura.

#### AT11. "Visual fallback é gratuito"
Cada move por whiteout+image adiciona ~20-50KB. PDF de 100 edições visual = +5MB. Native rebake economiza.

#### AT12. "Toda fonte permite embedding"
**Não.** OS/2.fsType pode proibir (`0x0002` Restricted, `0x0008` No Subsetting). Verificar antes (SQ1 A.2).

#### AT13. "Helper pode confiar no input do modelo C++"
Modelo C++ pode estar com índices de stream stale (PDF mudou entre inspect e apply). Helper sempre re-valida. Já fazemos.

#### AT14. "GUI thread pode chamar helper síncrono"
Helper de PDF grande pode levar segundos. Sempre via QFutureWatcher / QProcess assíncrono. UI bloqueada = bug.

#### AT15. "Operação aplicada == operação válida"
qpdf --check pode passar e o PDF ainda renderizar errado em algum viewer. Sempre Render Diff Test (Q1).

---

## Glossário PDF

Para agentes que não viram a spec PDF (ISO 32000-1 / 32000-2). Não exaustivo; foca o que o fork toca.

- **Base14**: 14 fontes que todo viewer suporta sem embedding (Helvetica, Times, Courier × 4 estilos cada + Symbol + ZapfDingbats).
- **BT...ET**: bloco de texto. Operadores `Tj`/`TJ` só fazem sentido dentro.
- **CID (Character ID)**: índice de glifo em CIDFont. Geralmente 2 bytes.
- **CIDFont**: fonte composta (Type0). Usa CMap para mapear bytes → CID → glyph.
- **CMap**: tabela que mapeia bytes do stream → caracteres ou CIDs. `Identity-H` = identity 2-byte.
- **Content Stream**: sequência de operadores que renderizam a página. Acessível via `/Contents`.
- **CTM (Current Transformation Matrix)**: matriz de transformação do sistema de coordenadas.
- **/Encrypt**: dicionário de criptografia. PDFs cifrados.
- **fontTools**: lib Python para ler/manipular OTF/TTF/CFF.
- **GID (Glyph ID)**: índice de glifo na fonte; em simple fonts vem do cmap.
- **HarfBuzz**: biblioteca C de shaping. uharfbuzz é binding Python.
- **Identity-H**: CMap CIDFont onde CID == GID, 2 bytes big-endian.
- **OCG (Optional Content Group)**: layers PDF.
- **OS/2.fsType**: 16 bits que codificam direitos de embedding da fonte.
- **pikepdf**: lib Python (wrapper qpdf) para manipular PDF estruturalmente.
- **Reflow**: requebrar parágrafo após edição. Não nativo do PDF; engine externo necessário.
- **Subset prefix**: prefixo de 6 letras `XXXXXX+` no FontName indicando subset.
- **Tj**: operador "show text".
- **TJ**: operador "show text array" (com kerning).
- **Tm**: text matrix; posiciona texto absoluto.
- **ToUnicode**: CMap inversa que mapeia CID/glyph → Unicode. Necessária para `pdftotext` funcionar.
- **Type0**: fonte composta (geralmente CIDFont).
- **Type1**: fonte tipo PostScript. Raro hoje.
- **TrueType**: TTF. /FontFile2 no PDF.
- **OpenType / CFF**: OTF / Type1C. /FontFile3 no PDF.
- **XObject**: objeto reutilizável. Imagens (`/Subtype /Image`) ou Form (`/Subtype /Form`).
- **XMP**: metadados padrão Adobe (RDF/XML). `/Metadata` stream.
- **PDF/A**: padrão de arquivamento.
- **PDF/UA**: padrão de acessibilidade.
- **PDF/X**: padrão de print production.

---

## Cronograma indicativo

Não promete datas; indica ordens de magnitude para planejamento.

### Curto prazo (próximas 4-8 semanas)

- Trilha 0 itens 0.1 (pacotificação) e 0.2 (RDT) — pré-requisito para tudo.
- Side Quest 1 Fase A (re-subset preservando glyph-set) — destrava A.2 e B.
- Trilha A.3.6 (extrair imagem) ou A.3.5 (imagem do clipboard) — próximos incrementos após recorte/rotação.

### Médio prazo (3-6 meses)

- Side Quest 1 Fases B, C, D.
- Side Quest 2 (engine de reflow) — esforço maior.
- Trilha C.4-C.6 (headers/footers/Bates/watermarks).
- Trilha A.4.1-2 (edição vetorial básica).

### Longo prazo (6-12 meses)

- Side Quest 3 (redaction real).
- Side Quest 4 (form engine).
- Trilha G (accessibility completo).
- Trilha H expandida (edit with AI, smart redaction).

### Continuamente

- Trilha 0 (qualidade).
- Trilha J (performance) reativa quando user reporta lentidão.
- Bug-driven test growth (Q4).

---

## Como agentes devem usar este documento

1. **Antes de qualquer mudança** em `Editar PDF`: ler seção relevante deste plano. Se a mudança não está em nenhuma trilha, parar e propor adição de item ao plano antes de implementar.
2. **Side quests** têm seu próprio documento; este plano é índice. Para implementar SQ1, ler `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md`.
3. **Ao concluir item**: atualizar [Dashboard de progresso](#dashboard-de-progresso). Mover de "proposto" para "em andamento" no commit que começa; para "concluído" no commit que satisfaz Definition of Done.
4. **ADR**: se decisão maior surgir (escolha de lib, formato de dados), adicionar ADR-NNN. Não improvisar.
5. **Armadilhas**: se descobrir armadilha nova, adicionar a [Armadilhas conhecidas](#armadilhas-conhecidas).
6. **Não regredir**: `git revert` é a regra de ouro. Se ficou pior que antes, reverter primeiro, redesenhar depois.
7. **Render Diff Test**: assim que Trilha 0.2 estiver pronta, RDT é obrigatório para qualquer mudança que afete saída.

---

## Notas de revisão

- **v1 (2026-05-06)**: ChatGPT 5.5 Pro. Estrutura linear Fase 0-8. Subestimou complexidade de trilhas paralelas; chamou reflow de "impossível em open source". Preservado em `PDF_EDITING_DEVELOPMENT_PLAN_v1_2026-05-06.md`.
- **v2 (2026-05-08, este documento)**: reorganização em trilhas paralelas. Articula princípios de arquitetura/qualidade (P1-P10, A1-A10, Q1-Q8). Adiciona ADRs e armadilhas. Propõe Side Quests 2-5. Incorpora estado real do fork em 2026-05-08. Reescreve North Star com não-objetivos explícitos. Estabelece reflow como meta concreta (SQ2), não impossibilidade.
