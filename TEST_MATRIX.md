# Matriz de testes do Okular Enhanced

Esta matriz evita que o fork evolua como um conjunto de patches sem regressão verificável. Antes de publicar mudanças, escolha as camadas afetadas e execute a validação correspondente. Quando houver dúvida, rode a camada inteira.

## Camadas

| Camada | Quando rodar | Comando principal | Evidencia esperada |
| --- | --- | --- | --- |
| Helper PDF / paginas | Alteracoes em `tools/okular-native-bookmark`, bookmarks nativos, mutacoes de paginas ou fixtures PDF | `/usr/bin/python3.14 tools/test_okular_native_bookmark_cross_device.py` | Todos os testes passam; hoje cobre outlines, paths em outro filesystem, insert/move/delete/extract/rotate/duplicate/reverse/replace/split/swap/interleave/crop/resize |
| Helper PDF / edicao | Alteracoes em `tools/okular-pdf-edit`, `part/pdfedit*` ou no modo `Editar` | `/usr/bin/python3.14 tools/test_okular_pdf_edit.py` | Todos os testes passam; hoje cobre texto, fontes padrao, fonte de sistema embutida, decoracao de texto, reconstrucao por `basePdf`, retangulo, elipse, linha, imagem, whiteout, tarja visual, z-order, paths com espacos/acentos, PDF protegido, arquivo sem permissao e rollback |
| Helper PDF / OCR | Alteracoes em `tools/okular_pdf_edit_pkg/ocr/*`, `part/pdfocrdialog.*` ou comandos OCR do helper | `/usr/bin/python3.14 tools/test_okular_pdf_edit_ocr.py` e `cd /tmp && okular-pdf-edit list-ocr-languages` apos sync runtime | Testes de validacao e round-trip passam; helper instalado enumera `grc`, `lat`, `por`, `eng` a partir de um diretorio neutro |
| Helper PDF / fontes SQ1 | Alteracoes em `tools/okular_pdf_edit_pkg/fonts/*`, subset/embedding, ToUnicode, `editOriginalTextRebake` ou gating de texto importado nao-Base14 | `/usr/bin/python3.14 tools/test_font_subset_embedding.py` | Direitos de embedding, extracao de `/FontFile2`, cache de subset, encoding WinAnsi, instalacao de subset, round-trip searchable via `pdftotext`, `qpdf --check`, `pdffonts` e fallback por glifo ausente |
| Render Diff Test / QA visual | Alteracoes que mudam a saida visual de PDFs salvos ou fixtures do helper | `PYTHONPATH=tools /usr/bin/python3.14 -m okular_pdf_edit_pkg.qa.render_diff before.pdf after.pdf --tolerance 0.001` e `PYTHONPATH=tools /usr/bin/python3.14 -m okular_pdf_edit_pkg.qa.csi_check after.pdf` | Comparacao de pixels dentro da tolerancia; invariantes de content stream OK; para unittest, usar `@with_render_diff` de `okular_pdf_edit_pkg.qa.fixture_runner` |
| Compilacao Python | Antes de commit em scripts Python | `/usr/bin/python3.14 -m py_compile tools/okular-native-bookmark tools/test_okular_native_bookmark_cross_device.py tools/okular-pdf-edit tools/test_okular_pdf_edit.py` | Nenhum erro de sintaxe; remover `tools/__pycache__/` antes do commit |
| IA/contexto | Alteracoes em `part/aicontext.*`, `part/aichatdialog.*`, `part/aiopenai.*`, `part/aigemini.*`, `part/aiconfigdialog.*` | Build do `okularpart` e teste manual com provedor desativado e ativado | Sem envio quando provedor desativado; custo/contexto exibidos; cache respeita `CacheContextText` |
| UI/shell e abas | Alterações em `shell/*` ou no padrão de abertura | Build dos targets `okular mainshelltest annotationtoolbartest`; executar os testes em D-Bus privado com `QT_QPA_PLATFORM=offscreen` e `QT_PLUGIN_PATH=<build-dir>/bin:/usr/lib/qt6/plugins` | Barra visível com um PDF, nomes corretos, toolbars acima das abas, fechamento/reabertura/restauração de sessão e anotação entre documentos |
| UI/part | Alteracoes em `part/pageview.*`, `part/part.*`, `part/toc.*`, `part/part.rc` | `cmake --build <build-dir> --target okularpart -j "$(nproc)"` | `okularpart.so` linka sem erros; acoes aparecem no lugar certo; menus antigos fora do modo novo continuam intactos |
| Instalação de plugin | Qualquer mudança destinada ao uso no Okular local | Backup timestampado, `install`, hash e `ldd` | Hash do build igual ao instalado; `ldd ... | grep 'not found' || true` sem bibliotecas faltando |
| Rollback | Qualquer mutação PDF ou instalação do plugin | Conferir backup temporário do PDF ou backup do plugin | Há caminho claro para restaurar o PDF/plugin anterior |
| Documentacao | Mudancas persistentes no fork, sistema ou workflow | `git diff --check` | Changelog do fork e, se aplicavel, `~/SYSTEM_CHANGELOG.md` atualizados |
| CI GitHub Actions | Em `push`, `pull_request` ou execução manual | `.github/workflows/ci.yml` | Contêiner Arch executa as quatro suítes Python, compila `okularpart` e roda `pdfeditmodeltest`/`aicontexttest` |

## Sequencia canonica para mudancas no Organizar paginas

```bash
cd ~/okular
git status -sb --untracked-files=all
git diff --check
/usr/bin/python3.14 tools/test_okular_native_bookmark_cross_device.py
cmake --build /tmp/okular-build-preserve-20260505 --target okularpart -j "$(nproc)"
ldd /tmp/okular-build-preserve-20260505/bin/kf6/parts/okularpart.so | rg 'not found' || true
```

Se o build ativo mudar, descubra antes:

```bash
ls -d build-* /tmp/okular-build-* 2>/dev/null
```

## Testes manuais minimos do Organizar paginas

Use uma copia descartavel de PDF local.

1. Entrar em `Organizar`.
2. Selecionar paginas com Ctrl e Shift.
3. Clicar com o botao direito em pagina selecionada e confirmar que a selecao inteira permanece.
4. Testar mutacoes reais: excluir, extrair, girar, duplicar, reverter, trocar duas paginas, substituir por outro PDF, intercalar com PDF de mesma contagem, cortar margens e redimensionar.
5. Testar `Dividir` em uma pasta temporaria e confirmar que o PDF original nao foi mutado.
6. Fechar sem salvar e confirmar que o fluxo `Salvar` / `Descartar` / `Cancelar` preserva rollback.
7. Sair do organizador e confirmar que menu de contexto normal do Okular nao foi alterado.

## Sequencia canonica para mudancas no Editar PDF

Antes da sequencia de comandos, mapear a mudanca para o `PDF_EDITING_DEVELOPMENT_PLAN.md` v2:

- identificar a trilha 0/A-J ou side quest SQ1-SQ5;
- ler documento dedicado quando houver side quest, especialmente `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md` para SQ1;
- prever se o patch exige atualizar dashboard de progresso, ADR, fixtures novas, Render Diff Test ou CSI/file-integrity check.

```bash
cd ~/okular
git status -sb --untracked-files=all
git diff --check
/usr/bin/python3.14 -m py_compile tools/okular-pdf-edit tools/test_okular_pdf_edit.py
/usr/bin/python3.14 tools/test_okular_pdf_edit.py
/usr/bin/python3.14 tools/test_font_subset_embedding.py
cmake --build /tmp/okular-build-preserve-20260505 --target okularpart -j "$(nproc)"
ldd /tmp/okular-build-preserve-20260505/bin/kf6/parts/okularpart.so | rg 'not found' || true
```

Como a infraestrutura da Trilha 0.2 existe, acrescente Render Diff Test para qualquer mudanca que altere pixels no PDF salvo. Quando a Trilha 0.3/0.6 estiver envolvida, validar tambem fixture matrix e schema do protocolo helper <-> C++.

Para mudanças de IA/cache/histórico, acrescente:

```bash
cmake --build /tmp/okular-build-preserve-20260505 --target aicontexttest -j "$(nproc)"
QT_QPA_PLATFORM=offscreen /tmp/okular-build-preserve-20260505/bin/aicontexttest
```

## Testes manuais minimos do Editar PDF

Use uma copia descartavel de PDF local.

1. Confirmar o botao `Editar` na toolbar principal logo ao lado de `Organizar`.
2. Entrar em `Editar` e confirmar que a toolbar `Editar PDF` aparece sem esconder a toolbar de anotacao.
3. Criar texto, retangulo, elipse, linha, imagem, whiteout e tarja visual.
4. Selecionar, mover pelo corpo e redimensionar pelos oito handles.
5. Editar texto por duplo clique; alterar fonte/tamanho/estilo com uma fonte do sistema, sublinhado/tachado, cor de texto/linha, preenchimento, espessura e z-order.
6. Usar `Ctrl+Z`/`Ctrl+Y`, duplicar e excluir um item.
7. Aplicar as edicoes e confirmar que os overlays continuam editaveis na sessao; editar o texto recem-aplicado, salvar de novo e confirmar que o PDF nao duplica a versao anterior do overlay.
8. Fechar sem salvar e confirmar que o backup temporario restaura o PDF anterior.
9. Reabrir depois de salvar e verificar que os overlays persistiram no arquivo.
10. Confirmar que `Organizar`, anotacoes, IA e bookmarks nativos continuam funcionando.

## Criterios para instalar no sistema

Nunca instale `okularpart.so` sem:

- build recem-validado;
- backup timestampado do plugin atual em `/usr/lib/qt6/plugins/kf6/parts/`;
- hash SHA-256 do artefato de build e do instalado;
- `ldd` sem `not found`;
- entrada em `OKULAR_AI_TRANSLATION_CHANGELOG.md`;
- entrada em `~/SYSTEM_CHANGELOG.md` quando o plugin instalado foi alterado.
