# Okular Enhanced

[![CI](https://github.com/ricardokraft11/okular-enhanced/actions/workflows/ci.yml/badge.svg)](https://github.com/ricardokraft11/okular-enhanced/actions/workflows/ci.yml)
[![License: GPL-2.0-or-later](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)

*Read in [English](README.md).*

Fork experimental do [Okular](https://okular.kde.org/) voltado a leitura acadêmica e manipulação de PDFs. O projeto preserva o visualizador do KDE e acrescenta, de forma incremental, quatro frentes: assistência por IA, bookmarks nativos, organização de páginas e edição de conteúdo PDF.

> **Estado do projeto:** protótipo funcional em desenvolvimento. Não há pacote binário nem garantia de estabilidade ou compatibilidade com PDFs arbitrários. Use cópias de arquivos importantes.

Este repositório não é um produto oficial do KDE e não implica endosso do projeto Okular. O upstream canônico continua em [invent.kde.org/graphics/okular](https://invent.kde.org/graphics/okular).

## Recursos principais

| Área | Estado | O que existe hoje |
| --- | --- | --- |
| **Assistência por IA** | Experimental | Resumo local; conversas opcionais com OpenAI e Gemini; contexto limitado e estimativa de custo; chaves no KWallet. Claude aparece na interface, mas ainda não possui integração de rede. |
| **Bookmarks nativos** | Funcional | Criação, renomeação, remoção e reorganização por arrastar e soltar, gravadas no outline do próprio PDF. |
| **Organização de páginas** | Funcional/experimental | Visão em miniaturas; seleção múltipla; inserção, exclusão, extração, duplicação, rotação, reordenação, substituição, divisão, intercalação, corte e redimensionamento. |
| **Edição de PDF** | Experimental | Texto, formas, imagens, whiteout e tarja visual; seleção, redimensionamento, estilos, clipboard e undo/redo; edição conservadora de alguns objetos existentes e fallback visual para casos complexos. |

## Limites importantes

- **Não é um substituto completo para Acrobat ou Foxit.** A edição semântica de objetos existentes ainda é deliberadamente conservadora.
- **“Tarja visual” não é redação segura.** Ela cobre visualmente a página, mas não garante a remoção do conteúdo subjacente.
- Fontes complexas, CMaps, Form XObjects, clipping, gradientes e paths arbitrários podem exigir fallback raster/visual e perder selecionabilidade.
- As mutações atuam em arquivos locais e graváveis. PDFs protegidos, remotos ou sem permissão devem falhar sem alteração parcial.
- As integrações externas de IA só enviam conteúdo quando o usuário aciona uma conversa. Leia [SECURITY.md](SECURITY.md) antes de habilitá-las.

## Arquitetura do fork

A interface permanece em C++/Qt/KDE. Operações de PDF ficam isoladas em helpers Python testáveis:

```text
part/
  aichatdialog.*          interface de conversa
  aiconfigdialog.*        provedores, limites e privacidade
  aicontext.*             preparação do contexto do PDF
  pdfeditmodel.*          modelo e histórico de edição
  pdfeditcontroller.*     ponte entre a UI e o helper
  pageview.*              edição e organização visual
  toc.*                   bookmarks/outlines

tools/
  okular-native-bookmark  outlines e operações de página (pikepdf)
  okular-pdf-edit         edição e inspeção de conteúdo
  okular_pdf_edit_pkg/    engine modular do helper
```

O desenho procura manter falhas de parsing/mutação fora do processo da interface e cobrir as operações com testes automatizados.

## Build local

A configuração mais testada é Arch Linux/CachyOS com Qt 6 e KDE Frameworks 6. Em outras distribuições, adapte os nomes dos pacotes.

Dependências principais:

- compilação: CMake, Ninja, Extra CMake Modules, Qt 6 e KDE Frameworks 6;
- PDF: Poppler/Qt 6, qpdf, pikepdf e Pillow;
- edição de fontes: fontTools e fontconfig;
- testes: Python 3, pytest e as dependências opcionais das áreas testadas.

Configuração e build direcionado:

```bash
git clone https://github.com/ricardokraft11/okular-enhanced.git
cd okular-enhanced

cmake -S . -B build -G Ninja \
  -DBUILD_TESTING=ON \
  -DFORCE_NOT_REQUIRED_DEPENDENCIES=KF6DocTools

cmake --build build --target okularpart pdfeditmodeltest aicontexttest -j "$(nproc)"
```

Também existe um helper de build para ambientes Arch-like:

```bash
tools/build-okularpart-local.sh
```

## Testes

A matriz completa e os pré-requisitos estão em [TEST_MATRIX.md](TEST_MATRIX.md). O conjunto principal é:

```bash
/usr/bin/python tools/test_okular_native_bookmark_cross_device.py
/usr/bin/python tools/test_okular_pdf_edit.py
/usr/bin/python tools/test_font_subset_embedding.py
/usr/bin/python tools/test_okular_pdf_edit_ocr.py

QT_QPA_PLATFORM=offscreen build/bin/pdfeditmodeltest
QT_QPA_PLATFORM=offscreen build/bin/aicontexttest
```

A CI do GitHub executa os helpers Python, compila `okularpart` e roda os testes C++ específicos do fork em um contêiner Arch Linux.

## Instalação local do plugin

Para testar sem substituir o pacote oficial, instale o plugin em um prefixo do usuário:

```bash
mkdir -p ~/.local/lib/qt6/plugins/kf6/parts
install -m 755 build/bin/kf6/parts/okularpart.so \
  ~/.local/lib/qt6/plugins/kf6/parts/okularpart.so
```

Garanta que o Qt procure o prefixo local antes de `/usr`:

```bash
export QT_PLUGIN_PATH="$HOME/.local/lib/qt6/plugins:/usr/lib/qt6/plugins"
```

Feche todos os processos do Okular antes de reabrir. Para reverter, remova ou renomeie o plugin em `~/.local`; o pacote oficial em `/usr` volta a ser usado.

Os helpers usados em runtime também precisam estar acessíveis pelo `PATH` ou pelo diretório de dados da aplicação. O script abaixo sincroniza o wrapper e o pacote Python:

```bash
tools/sync-okular-pdf-edit-runtime.sh
```

## Documentação

- [CHANGELOG.md](CHANGELOG.md): mudanças públicas relevantes.
- [CONTRIBUTING.md](CONTRIBUTING.md): como propor correções e validar alterações.
- [SECURITY.md](SECURITY.md): privacidade, provedores externos e reporte de vulnerabilidades.
- [TEST_MATRIX.md](TEST_MATRIX.md): validação por camada.
- [PDF_EDITING_DEVELOPMENT_PLAN.md](PDF_EDITING_DEVELOPMENT_PLAN.md): roteiro técnico do editor de PDF.
- [FORK_TODO.md](FORK_TODO.md): limitações e prioridades atuais.
- [UPSTREAM_REBASE.md](UPSTREAM_REBASE.md): política de sincronização com o KDE.

## Contribuição e suporte

Relatos reproduzíveis e pull requests pequenos são bem-vindos. Use PDFs sintéticos ou redistribuíveis; não publique documentos confidenciais como fixtures. Veja [CONTRIBUTING.md](CONTRIBUTING.md).

Para bugs do Okular original, use os [canais oficiais do KDE](https://bugs.kde.org/). Issues deste repositório devem se limitar às extensões do fork.

## Licenciamento e atribuição

O código deriva do Okular e preserva os avisos SPDX e as atribuições contidas nos arquivos do projeto KDE. O repositório contém arquivos sob licenças compatíveis distintas; os textos integrais estão em [`LICENSES/`](LICENSES/). A licença aplicável a cada arquivo é indicada no respectivo cabeçalho SPDX.
