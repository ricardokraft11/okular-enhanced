# Catalogo de fixtures PDF dificeis

Este catalogo lista fixtures pequenas e versionadas que ajudam a proteger o fork contra regressao em PDFs reais. Nem toda fixture precisa viver em `fixtures/`: quando o Okular upstream ja traz o arquivo em `autotests/data`, referencie-o aqui e reutilize-o.

## Fixtures existentes

| Caso | Arquivo | Uso |
| --- | --- | --- |
| Matriz Track 0 `Editar PDF` | `fixtures/pdfs/` | Fixtures sinteticos versionados por trilha, com `.expected.json` derivado de `inspect-page` e `.scenario.md` explicando o caso |
| Baseline de benchmark Track 0 | `fixtures/benchmarks/pdf-edit-baseline.csv` | Baseline inicial de `bench inspect` para detectar regressao > 20% |
| PDF simples de multiplas paginas | `autotests/data/simple-multipage.pdf` | Smoke test de navegacao, organizador e contagem de paginas |
| PDF protegido por senha | `autotests/data/protected.pdf` | Confirmar falhas honestas em mutacoes/salvamento quando senha ou permissao impedem escrita |
| Links internos | `autotests/data/pdf_with_internal_links.pdf` | Validar destinos internos e navegacao |
| Links/URI | `autotests/data/pdf_with_links.pdf` | Validar que outlines e acoes URI nao sao destruidos por edicoes de bookmark |
| TOC/reload | `autotests/data/tocreload.pdf` | Conferir reload visual apos mutacao de PDF |
| PDF de teste da UI de IA | `fixtures/ai-menu-test.pdf` | Smoke test dos menus/acoes de IA do fork |

## Fixtures geradas nos testes do helper

`tools/test_okular_native_bookmark_cross_device.py` gera PDFs temporarios para:

- escrita atomica quando temporario e PDF ficam em filesystems diferentes;
- outlines com destino de pagina comum;
- outline com acao URI e `page=None`;
- prevencao de ciclos em bookmarks;
- paths com diretorio temporario;
- insercao de paginas de outro PDF;
- pagina em branco herdando tamanho da vizinha;
- mover uma pagina e mover selecao por ranges;
- deletar mantendo ao menos uma pagina;
- extrair sem mutar origem;
- girar paginas selecionadas;
- duplicar paginas selecionadas;
- reverter ordem de selecao;
- trocar exatamente duas paginas;
- substituir selecao por outro PDF;
- dividir selecao em um PDF por pagina;
- intercalar selecao com PDF de mesma contagem;
- cortar por CropBox;
- redimensionar MediaBox/CropBox com escala de conteudo.

## Lacunas a criar como fixtures versionadas

Preferir PDFs pequenos, gerados por script, sem conteudo privado.

| Prioridade | Caso | Fixture sugerida | Observacao |
| --- | --- | --- | --- |
| Alta | Path com espacos e caracteres nao ASCII | `fixtures/pdf-paths/com espaco/acentuacao.pdf` | Testar helper e UI com quoting real |
| Alta | PDF em filesystem diferente | Gerado em `/tmp` e copiado para mount local durante teste | Ja coberto parcialmente por tmp dentro do helper; manter caso manual para instalacao |
| Alta | Paginas rotacionadas mistas | `fixtures/page-operations/rotated-pages.pdf` | Confirmar crop/resize/rotate combinados |
| Media | Outlines sem pagina e destinos remotos | `fixtures/bookmarks/action-only-outline.pdf` | Hoje coberto por teste programatico; versionar se aparecer regressao visual |
| Media | PDF com formularios/assinatura | `autotests/data/pdf_with_signature.pdf`, `autotests/data/formSamples.pdf` | Mutacoes devem falhar ou preservar de modo honesto |
| Media | PDF/A ou protegido contra edicao | Fixture pequena a gerar | Validar mensagens antes de mutar |

## Regra de curadoria

Nao adicionar PDFs privados, livros inteiros ou documentos de trabalho de Ricardo. Se uma regressao exigir fixture derivada de arquivo real, reduza para o menor PDF sintético que reproduza o problema.

## Comandos Track 0

```bash
PYTHONPATH=tools /usr/bin/python3.14 -m okular_pdf_edit_pkg.qa.fixture_matrix generate --root fixtures/pdfs --force
PYTHONPATH=tools /usr/bin/python3.14 -m okular_pdf_edit_pkg.qa.fixture_matrix validate --root fixtures/pdfs
PYTHONPATH=tools /usr/bin/python3.14 -m okular_pdf_edit_pkg.qa.bench inspect fixtures/pdfs/objects/text-base14-tj.pdf --iterations 5 --csv fixtures/benchmarks/pdf-edit-baseline.csv
```
