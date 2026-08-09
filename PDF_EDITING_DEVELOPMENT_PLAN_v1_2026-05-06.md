# Plano de desenvolvimento da feature de edição de PDFs

Fonte inicial: `~/Documentos/plano-desenvolvimento-edicao-fork-okular.md`, escrito como orientação externa do ChatGPT 5.5 Pro e integrado ao fork em 2026-05-06.

Este é o roteiro de alto nível para evoluir o modo `Editar PDF` do fork. Ele deve orientar agentes futuros antes de implementar mudanças em `part/pdfeditmodel.*`, `part/pdfeditcontroller.*`, `part/pageview.*`, `tools/okular-pdf-edit`, testes, UX de edição ou redaction.

## Fase 0

Conclui um levantamento detalhado dos requisitos de um editor de PDF à altura do Foxit Editor e do Acrobat Pro, avaliei as bibliotecas de código aberto disponíveis e delineei um caminho para os protótipos. Abaixo estão as escolhas recomendadas para cada um dos três pontos da fase 0.

### 1. Levantamento de requisitos – o que a interface deve oferecer

Os editores proprietários trazem três grupos de funcionalidades que servem de referência:
1. Edição de texto e objetos – Foxit permite editar parágrafos inteiros com “reflow” automático, tabelas e formatações sem quebrar o layout, e oferece controle preciso sobre imagens (mover, redimensionar, rodar, substituir). Também suporta controle de layout (ligar blocos de texto, juntar ou dividir seções), cabeçalhos/rodapés, marcas‑d’água, fundos e inserção de mídias (áudio/vídeo). O Acrobat Pro oferece recursos semelhantes: correção de erros, troca de fontes, recorte ou substituição de imagens, etc..
2. Automação e organização – Foxit automatiza tarefas repetitivas (batch processing), reordena e compara páginas, mescla/divide documentos, exporta para Word/Excel/PowerPoint, cria formulários e oferece OCR de alto nível. O Acrobat Pro inclui OCR para tornar scans editáveis, exportação para formatos Microsoft, fluxos de assinatura eletrônica e redacção permanente de informação sensível.
3. Segurança, colaboração e extra – Ambos suportam proteção com senha/permite/conhecimento, assinatura digital e colaboração em nuvem. O Foxit adiciona tradução automática, integração com AI para geração de imagens e chat, e geração de marcas d’água.
Para um fork do Okular, vale priorizar funcionalidades que sejam viáveis com bibliotecas de código aberto e que melhorem a experiência de edição:
- Edição de texto com reflow (ao menos inserir/remover texto e alterar fontes).
- Substituição e redimensionamento de imagens.
- Inserção de cabeçalhos/rodapés e marcas‑d’água.
- Redacção (ocultação permanente de conteúdo) e marcação de sensível.
- OCR para scans, possivelmente via integração com Tesseract/OCRmyPDF.
- Automação de tarefas simples como reorganizar páginas e otimizar o tamanho.
Funcionalidades avançadas como edição estruturada de tabelas, integração de vídeo e AI generativa ou tradução poderão ser planeadas para fases posteriores, uma vez que dependem de mecanismos complexos.

### 2. Análise técnica das bibliotecas disponíveis

Examinei as opções sugeridas (pikepdf, qpdf, poppler, pdfium) e outras bibliotecas open‑source de modificação de PDFs:
- pikepdf (Python/qpdf) – É um envoltório em Python do qpdf. Permite copiar, dividir/mesclar documentos, extrair ou substituir imagens e reorganizar páginas, além de otimizar ficheiros. Contudo é de baixo nível: não tem interface gráfica, exige manipulação manual das “content streams” e não oferece edição de texto pronta. O próprio manual alerta que modificar streams é complexo; só é seguro adicionar conteúdo no início ou fim, sendo necessário reescrever o fluxo inteiro e gerir o estado gráfico. Extrair texto é difícil e não suportado nativamente. Conclusão: útil para substituição de imagens, extração de páginas ou ajustes estruturais, mas insuficiente para edição de texto ou reflow.
- qpdf – Biblioteca e ferramenta de linha de comando em C++ que realiza transformações preservando o conteúdo: linearização, criptografia, mesclagem, etc. Tem um modo “QDF” que gera arquivos expansos para edição manual; destina‑se a reparos pontuais, não a edição de alto nível. A própria documentação admite que editar PDFs diretamente é difícil, pois os dados são comprimidos e amarrados por offsets. Portanto, qpdf é apropriado para manipulações estruturais (mesclar, cifrar, extrair objetos) mas não para editar texto ou gráficos.
- Poppler – É o motor de renderização utilizado pelo próprio Okular. Pode extrair texto/imagens e renderizar páginas, mas a biblioteca pública (poppler‑qt6) não fornece API para editar ou reescrever conteúdo. A lista de discussão afirma que editar PDFs não é objetivo do projeto; as operações suportadas limitam‑se a extração ou reorganização de páginas.
- PDFium e PyMuPDF – O PDFium original (da Google) é focado em renderização; existem SDKs comerciais (Pdfium.Net, PyMuPDF Pro) que permitem criar e modificar objetos (adicionar textos/imagens, preencher formulários, etc.), mas estas versões são proprietárias ou regidas por licenças restritivas (AGPL/quitclaim). PyMuPDF (MuPDF) oferece inserção de textos, imagens e gráficos como novos objetos, além de redacção; entretanto, editar texto existente é limitado e a licença AGPL exige que o seu fork permaneça compatível. Pode ser útil para inserir camadas novas (redacção, caixas de texto, formas), mas substituir texto existente exige reescrever completamente a página.
- PoDoFo – Biblioteca C++ que permite ler, criar e modificar PDF em memória e gravar novamente. Oferece classes para desenhar, criptografar, assinar e manipular fontes. Por ser C++ e GPLv2, integraria melhor com o código C++/Qt do Okular e permitiria criar novas páginas e objetos, substituir imagens ou adicionar novos textos. Contudo, a API não é estável e não fornece edições de alto nível (reflow de parágrafos, etc.), exigindo operar nos fluxos de desenho. Ainda assim, é a biblioteca open‑source mais próxima de uma solução de edição nativa.
- Outras bibliotecas – Há bibliotecas em outras linguagens (PDFBox, pdfcpu, pdf‑lib) que permitem alterar PDFs e até manipular texto, mas a integração em C++/Qt seria onerosa. A alternativa do LibreOffice Draw, testada pelo usuário, converte o PDF para um formato interno e depois o exporta novamente, o que altera o layout e não serve como base estável.
Escolha recomendada:
- Para tarefas estruturais e substituição de imagens: pikepdf/qpdf continuam úteis.
- Para adicionar objetos (novos textos, imagens, formas) e redacção: PyMuPDF (via Python) pode ser prototipado por agentes de IA para validar interações, mas a licença AGPL limita o uso em um produto distribuído; se o projeto permanecer aberto, isso não é problema.
- Para uma integração C++ com o Okular que permita geração de novas páginas e inclusão de objetos: PoDoFo é a melhor candidata. Embora exija manipular fluxos de conteúdo, ela suporta ler e escrever PDF e pode ser ligada diretamente a Qt. A equipe deverá avaliar o custo de estabilidade da API.
- A edição de texto existente com reflow automático, tal como Foxit/Acrobat, não está disponível em bibliotecas de código aberto. Para alcançar algo similar, será preciso adotar uma estratégia “híbrida”: localizar o texto usando reconhecimento de layout (via OCR ou APIs de AI), ocultar o texto original com uma camada de redacção e inserir novo texto sobreposto. Isso é viável com PyMuPDF ou PoDoFo, mas não é uma edição “nativa” de parágrafos.

### 3. Prototipação – como orientar os agentes de IA

A experiência com os agentes mostrou que a granularidade nos prompts e a modularidade das implementações são cruciais. Sugere‑se seguir as seguintes etapas para cada funcionalidade:
1. Prototipar em scripts independentes – Antes de integrar ao Okular, criar scripts Python ou pequenos programas C++ que exercitem a biblioteca escolhida.
  - Usar pikepdf para substituir imagens e salvar.
  - Usar PyMuPDF para adicionar caixas de texto em posições específicas, desenhar formas de redacção e exportar o resultado.
  - Usar PoDoFo para abrir um PDF, adicionar uma nova página, inserir um bloco de texto e gravar.
Estes protótipos devem comprovar que a biblioteca consegue realizar a operação desejada.
2. Camada de abstração no Okular – Definir uma interface interna (por exemplo, PdfEditEngine) que encapsule as operações de edição: replaceImage(page, imageId, newImage), addText(page, rect, text, font), addRedaction(page, rect), applyOCR(file), etc. A implementação poderá chamar pikepdf ou PoDoFo dependendo da tarefa.
3. Reflow simulado – Para edição de parágrafos:
  - Implementar um módulo que usa OCR ou extração de texto para identificar blocos e suas coordenadas;
  - Remover o bloco original via redacção (tapando com um retângulo branco ou marcando para não ser exibido);
  - Inserir o novo texto como um objeto de desenho ajustado à largura desejada, recalculando quebras de linha manualmente (a biblioteca não faz reflow).
Isso deve ser prototipado com casos simples antes de generalizar.
4. Integração de OCR – Integrar ocrmypdf (que utiliza Tesseract) para converter PDFs digitalizados em PDFs com camada de texto. Isso pode ser invocado pelo agente via CLI e depois manipulado por pikepdf/PoDoFo.
5. Redacção nativa – Usar PyMuPDF ou PoDoFo para adicionar anotações de redacção permanentes (cobrir texto e remover o conteúdo subjacente). Prototipar em scripts; depois incorporar na UI como ferramenta com seleção de área.
6. Batch processing e otimização – Empregar pikepdf para compressão/otimização de imagens. Prototipar um comando que percorre as páginas, redimensiona imagens acima de certo DPI e regrava.
Durante cada protótipo, a IA deve:
- Salvar logs e notas no changelog sobre cada tentativa (o que foi tentado, limitações encontradas).
- Isolar cada funcionalidade em arquivos/funções separados para facilitar testes e revisões.
- Validar o resultado manualmente (abrir o PDF no Okular original para verificar se a modificação se comporta como previsto).
Ao final de cada ciclo de prototipagem bem-sucedida, a funcionalidade é incorporada ao PdfEditEngine e conectada à interface do Okular com comandos (botões, menus contextuais, etc.). Manter a mesma abordagem modular e iterativa que rendeu bons resultados nas features anteriores (organizador de páginas e bookmarks).

### Considerações finais da fase 0

- A engenharia de “reflow” de texto, mesmo parcial, exigirá algoritmos complexos e pode não atingir o nível dos softwares proprietários. Seja claro no changelog sobre limitações e avise os usuários que algumas edições podem quebrar o layout.
- Preferir bibliotecas com licenças compatíveis com GPL (o Okular é GPL). PoDoFo e pikepdf atendem; PyMuPDF exige distribuir o fork sob AGPL se for utilizado.
- Manter a documentação atualizada: adicione ao README uma seção “Edição de PDF” explicando as bibliotecas escolhidas, limitações e comandos básicos. Anote no changelog cada decisão e resultado de protótipos.
Com esse estudo de requisitos, análise técnica e plano de prototipagem, os agentes podem iniciar a fase de implementação com base em decisões fundamentadas e metas realistas.

## Fase 1: Consolidação do modo de overlays atual

Estado em 2026-05-07: concluída para o escopo de overlay. O fork agora tem edição inline de texto inserido, seleção múltipla, agrupamento operacional local, snapping/guias durante arraste, clipboard real, arraste entre páginas, presets persistentes de estilo, escolha de fonte/tamanho/estilo antes da criação de caixas de texto, suporte inicial a fontes do sistema com embedding via `fontconfig`/`fontTools`, sublinhado/tachado persistidos, undo/redo mais profundo, descarte de pendências, painel de operações pendentes e persistência via helper Python com respostas JSON estruturadas. Ao salvar, o helper pode reconstruir o PDF a partir do backup original (`basePdf`) e reaplicar os overlays atuais, evitando duplicação quando o usuário edita e salva de novo na mesma sessão. O texto inserido é quebrado por largura e clipado por altura do retângulo visual, aproximando o PDF salvo do `QTextEdit`/`QPainter`. A partir da Fase 2, objetos originais simples também são importados: texto Base14 simples pode ser editado e movido; retângulos `re` e elipses do padrão do helper podem ser movidos, redimensionados e reestilizados; texto/forma/imagem originais podem ser excluídos quando o helper tem uma faixa segura de content stream; e objetos complexos podem ser movidos/excluídos por fallback visual (whiteout e crop raster do `basePdf`). Overlays salvos continuam editáveis apenas enquanto a sessão atual do modo `Editar` mantém o modelo vivo.

Antes de avançar para editar objetos existentes, é importante estabilizar o modo overlay:
1. Refinar UX: eliminar diálogos “Aplicar”; usar edição inline para texto inserido; permitir selecionar vários overlays e agrupar; adicionar guias de alinhamento e snapping; permitir copiar/colar; permitir arrastar para outras páginas.
2. Persistência robusta: migrar a lógica de gravação de overlays totalmente para o helper Python; expor uma API que retorne sucesso ou mensagem de erro estruturada.
3. Suporte a estilos reutilizáveis: permitir salvar presets de fonte/cor e aplicar rapidamente.
4. Pré‑visualização/undo: manter histórico mais profundo e possibilidade de cancelar múltiplas operações; exibir lista de operações pendentes.
5. Documentar as limitações: deixar claro no README que nesta fase o conteúdo original não é alterado.

## Fase 2: Importação e reconhecimento de objetos existentes

Para permitir edição real do conteúdo, o sistema precisa reconhecer os objetos existentes no PDF e representá‑los no modelo de edição. Proposta:
1. Leitura dos streams: estender tools/okular-pdf-edit com capacidade de ler o /Contents de uma página e decompor operações básicas (texto, retângulos, linhas, imagens) usando pikepdf.parse_content_stream.
2. Mapeamento para o modelo C++: adaptar PdfEditModel para incluir também objetos importados. Cada objeto deve armazenar sua posição, tipo, estilo e o stream original correspondente.
3. Visualização: no modo Editar, exibir caixas delimitadoras em volta dos objetos importados; distinguir visualmente overlays novos de conteúdo original.
4. Edição básica de texto existente: permitir selecionar um objeto de texto, editar o texto e atualizar o stream correspondente. Isso exigirá ajustar a matriz de texto e preservar a codificação de fonte; inicialmente suportar apenas fontes integradas simples (Helvetica/Times/Courier).
5. Edição de formas simples: permitir alterar cor/tamanho de retângulos e elipses existentes.
6. Salvamento: ao salvar, o helper deve substituir o stream original ou inserir um novo stream com correção de CTM (reutilizando a lógica de neutralização). Criar testes que modifiquem um PDF de exemplo e verifiquem a persistência sem corromper o documento.
Esta fase é tecnicamente desafiadora; recomenda‑se começar com PDFs sintéticos simples e aumentar a complexidade gradualmente.

Estado em 2026-05-07: pontos 1 a 6 implementados com dois caminhos. O caminho nativo continua conservador: o helper inspeciona `/Contents`, o C++ mapeia/importa os objetos, o `PageView` mostra caixas delimitadoras distintas, textos originais Base14 simples podem ser editados por `editOriginalText`, e retângulos `re`/elipses no padrão do helper podem ser redimensionados/reestilizados por `editOriginalShape`. O caminho visual cobre PDFs reais com fontes/CMaps complexos: objetos importados não nativamente editáveis podem ser excluídos por whiteout ou movidos por whiteout + crop raster do `basePdf` inserido como imagem. Ao salvar, o helper substitui content streams somente quando o alvo é nativamente seguro; fallback visual não remove semanticamente o conteúdo subjacente. Continuam fora deste recorte: reflow semântico, Form XObjects, clipping, transparência avançada, padrões/gradientes e redaction real.

Estado em 2026-05-08: a importação ficou menos granular e mais responsiva visualmente. `inspect-page` agrupa sequências adjacentes de comandos de texto na mesma linha/fonte/CTM quando o espaçamento é compatível; grupos atomizados são tratados como objetos únicos, mas não como texto nativamente editável. A inspeção também inclui miniaturas PNG/base64 dos objetos importados para que o `PageView` pinte uma prévia no novo retângulo durante o drag/resize. O menu contextual ganhou `Converter para overlay`, que remove/cobre o original e cria um overlay editável de texto, forma simples ou imagem recortada. Mover texto importado (single ou agrupado, qualquer fonte) agora reescreve `Tm` no content stream em vez de cair no fallback whiteout+imagem: texto continua selecionável, pesquisável e o arquivo não infla. A clunkness restante na movimentação foi resolvida com whiteout adaptativo ao fundo da página em tempo real e com agrupamento manual via Ctrl+clique para combinar sub-rects num bloco único movível.

A capacidade que ainda falta — **editar inline o texto importado preservando a fonte original** quando essa fonte é não-Base14 — é tratada na **Side Quest 1**: ver `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md`. Por que side quest e não Fase 2.x: a implementação correta exige um pipeline próprio de fontes (subsetting com FontTools, ToUnicode, embedding rights, fontconfig matching, shaping com HarfBuzz, suporte a CIDFont) que cresce em si mesmo até virar subprojeto. A side quest evolui em paralelo às fases sequenciais; cada fase dela é mergeável independentemente.

## Side Quest 1: Subset/embedding de fontes para edição inline

Status: proposta, ainda não iniciada.

Objetivo: editar inline o texto importado preservando a fonte original embutida no PDF, em vez de cair no fallback `visualOriginalObject` (whiteout + imagem) quando a fonte não é Base14. Sem isso, qualquer trecho em fonte Charter, Source Serif, Noto CJK ou similar precisa ser convertido para overlay (mudando de fonte) ou virar imagem (perdendo selecionabilidade).

A side quest tem 4 fases internas (A, B, C, D), cada uma mergeável e instalável de forma independente:

- **Fase A** — Re-subset preservando o glyph-set existente (rearranjar/excluir caracteres já presentes).
- **Fase B** — Adição de glifos novos via fontconfig matching (cobre escrita Latim/Cirílico/Grego/Hebraico).
- **Fase C** — Shaping com `uharfbuzz` e suporte completo a Type0/CIDFont (cobre CJK, Árabe, Devanagari, ligaturas).
- **Fase D** — Cache cross-edit, multi-bloco BT/ET, variable fonts, otimizações.

Cronograma estimado: ~180-230h de execução real, distribuídas em 18-23 semanas a 10h/semana.

Detalhes completos (princípios de design, contratos JSON, suite de testes obrigatória, fixtures, comandos de validação, riscos e mitigações, glossário PDF) em `PDF_EDITING_SIDEQUEST_FONT_SUBSET_EMBEDDING.md`.

Princípios não-negociáveis da side quest:
1. Cada fase entrega valor isolada; nenhuma fase depende da próxima estar pronta.
2. O fallback visual existente (`visualOriginalObject`) nunca regride — sempre fica como rede de segurança.
3. O helper continua modificando o PDF in-place (não substituir páginas inteiras via PDF temporário, isso quebraria cross-references, formulários, links).
4. Cache de subsets é parte do entregável, não otimização posterior — sem cache, o save de PDFs com várias edições fica inviável.
5. Toda decisão de fonte (matching, fallback, embedding policy) é determinística e logada.
6. Cada operação é atomicamente cancelável.
7. Limite duro: nunca processar fonte cujo `OS/2.fsType` proíba subsetting/edição.
8. PDFs com `/Encrypt` continuam no fallback visual.

## Fase 3: Manipulação de imagens e gráficos vetoriais

Depois de lidar com texto e formas simples:
1. Importar imagens existentes: usar pikepdf.PdfImage para extrair e substituir imagens embutidas. Permitir substituição por outra imagem via UI.
2. Editar vetores: permitir mover e redimensionar gráficos vetoriais (linhas, curvas). Inicialmente suportar retas e polígonos, deixando curvas Bezier para fases posteriores.
3. Agrupar e desagrupar: permitir que o usuário agrupe vários objetos para manipular em conjunto. Representar grupos no modelo e preservar a ordem de empilhamento.

## Fase 4: Ferramentas de layout avançado

1. Snapping e guias: implementar linhas de referência e “snap” ao mover ou redimensionar objetos, semelhante a editores de vetores.
2. Camadas: permitir alterar a ordem (Z‑order) arrastando itens na barra lateral; permitir bloquear/ocultar camadas.
3. Alinhamento e distribuição: ações para alinhar objetos (esquerda/centro/direita, topo/meio/base) e distribuir equidistantemente.
4. Mestre/Modelo de página: permitir definir elementos que se repetem em todas as páginas (como cabeçalhos) e editá‑los de forma centralizada.

## Fase 5: Redaction e segurança

1. Redaction real: implementar no helper uma operação que substitua o conteúdo subjacente por retângulos pretos e remova o texto correspondente do stream. Uma abordagem é usar pikepdf para redigir, definindo uma clipping path e desenhando um retângulo antes de descartar o conteúdo selecionado.
2. Metadados: permitir editar ou remover metadados sensíveis (autor, título, produtor).
3. Assinaturas digitais: avaliar suporte a preservação de assinaturas; alertar o usuário quando uma edição invalidar a assinatura.
4. Scripts e formulários: bloquear e alertar sobre scripts JavaScript embutidos que possam enviar dados; oferecer opção de removê‑los.

## Fase 6: Suporte a OCR e texto escaneado

1. OCR local: integrar uma biblioteca open‑source (Tesseract) para converter páginas escaneadas em texto editável, exibindo o texto como overlay alinhado.
2. Correção: permitir editar o texto reconhecido, recalcular o OCR apenas em zonas alteradas e gravar no PDF como texto real.
3. Layout preservado: manter a correspondência entre imagem escaneada e texto extraído, talvez oferecendo uma camada “visualizar OCR” para revisão.

## Fase 7: Otimização, teste e refinamento

- Testes: ampliar o conjunto de PDFs de teste incluindo documentos reais com variações (rotacionados, escalonados, formulários, imagens complexas). Manter testes de regressão para cada bug corrigido.
- Performance: otimizar a aplicação de mudanças em PDFs grandes, evitando reescrever todo o arquivo; usar incremental updates quando possível.
- Experiência de usuário: coletar feedback, ajustar atalhos, permitir customização de toolbars; disponibilizar preferências para controle de guias, grid e snapping.
- Internacionalização: atualizar arquivos .po a cada adição de string; envolver contribuidores para revisar traduções.

## Fase 8: Documentação e publicação

- Atualizar o README com uma descrição clara das capacidades do modo de edição, limitações conhecidas e instruções para uso.
- Incluir exemplos de antes/depois e capturas de tela (salvas em screenshots/).
- Atualizar o changelog com cada fase concluída, registrando arquivos alterados, testes e instruções de rollback.
- Se for apropriado, publicar release notes internas descrevendo a paridade alcançada com Foxit/Acrobat.

## Considerações finais

A ambição de transformar o Okular num editor de PDF comparável a Foxit ou Acrobat é elevada, mas o projeto já progrediu muito com a integração de IA, bookmarks nativos, organização de páginas e um modo de edição inicial. A chave para avançar é adotar uma metodologia incremental: cada melhoria deve ser pequena o suficiente para ser testada e revertida facilmente, mantendo a integridade do documento e a ergonomia do Okular. O plano proposto acima estrutura essa jornada em fases bem definidas, permitindo que agentes de IA atuem como auxiliares competentes sem sobrecarregar a capacidade de cada sessão. Por fim, manter a documentação viva – especialmente o changelog – garantirá que futuras contribuições compreendam o contexto e evitem repetir erros já solucionados.
