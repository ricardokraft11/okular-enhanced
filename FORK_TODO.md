# TODO real do fork Okular de Ricardo

Este arquivo separa as prioridades do fork privado do `TODO` herdado do Okular/KDE. O arquivo upstream ainda pode conter contexto histórico útil, mas não é o mapa de produto deste repositório.

O roteiro completo da feature de edição de PDFs está em `PDF_EDITING_DEVELOPMENT_PLAN.md` (v2, 2026-05-08), organizado em **trilhas paralelas** (Trilha 0 + A-J) e **side quests indexadas** (SQ1-SQ5). Use este TODO como índice curto de prioridades reais; use o plano como fonte para decompor trilhas, contratos JSON, ADRs, armadilhas conhecidas e Definition of Done.

## Prioridade alta

- Trilha 0 (qualidade engineering): pacotificação do helper Python (0.1) e Render Diff Test infrastructure (0.2). Pré-requisito para destravar todas as outras trilhas com confiança.
- Trilha A.2 / Side Quest 1 (Subset/embedding de fontes): começar pela Fase A (re-subset preservando glyph-set existente). Pré-requisito para Trilha B (reflow). Plano detalhado em `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md`.
- Trilha F / Side Quest 3 (Redaction sanitizante real): substitui o `Tarja visual` atual por remoção efetiva do conteúdo do stream. Plano dedicado a criar.
- Robustez de instalação: manter `part/part.rc`, XMLGUI local e `okularpart.so` instalados em sincronia, com rollback documentado.

## Prioridade média

- IA: implementar Anthropic/Claude de verdade ou remover a expectativa da UI; por enquanto a UI já declara que Claude é planejado.
- IA local: evoluir `Resumo local do PDF` de resumo heurístico para backend local opcional com modelo open-source, sem envio externo.
- Cache/histórico: revisar periodicamente limites padrão de purga automática e acrescentar botão explícito para limpar também o histórico local.
- Organização de páginas: amadurecer propriedades avançadas, rótulos de página, miniaturas incorporadas e transições apenas quando houver backend testável.
- Trilha A.3-A.4 (imagens e vetores): permitir substituição/recorte/ajustes de imagens existentes e edição de pontos Bézier, boolean ops, conversão texto↔path.
- Trilha B / Side Quest 2 (engine de reflow Knuth-Plass + HarfBuzz): meta de longo prazo que entrega reflow real ao requebrar parágrafos, equiparando Foxit/Acrobat. Plano dedicado a criar.
- Trilha C (operações de página avançadas): crop persistente, rotate persistente, headers/footers, watermarks, Bates numbering.

## Prioridade baixa

- UI: experimentar perfis compactos de toolbar e presets de ações, sem quebrar a personalização nativa do KXMLGUI.
- I18N: manter `po/okular-fork-local.pot` e as traduções `po/pt/okular.po`, `po/pt_BR/okular.po` e `po/es/okular.po` em dia para strings locais novas.
- Rebase upstream: usar `UPSTREAM_REBASE.md` para trazer correções do KDE sem apagar a arquitetura dos helpers Python.
- Publicação interna: acrescentar capturas antes/depois em `screenshots/` quando houver progresso visual real do modo de edição. Atualizar dashboard de progresso no plano principal a cada item movido para "concluído".

## Fora de escopo

- Ressuscitar metas antigas de KPDF que aparecem no `TODO` upstream.
- Copiar código do LibreOffice Draw; Draw continua sendo referência de UX, não dependência.
- Guardar chaves de API fora do KWallet.
