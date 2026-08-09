# Procedimento de rebase contra upstream KDE

Este fork deve acompanhar o Okular/KDE com disciplina. O objetivo deste procedimento e separar claramente:

- o upstream limpo do KDE;
- a branch principal deste fork;
- a lista de patches locais que tornam este fork diferente de Okular oficial.

Nunca faca push para `upstream`.

## Preparacao

Confira remotes:

```bash
cd ~/okular
git remote -v
```

Esperado:

```text
origin    https://github.com/ricardokraft11/okular-enhanced.git
upstream  https://invent.kde.org/graphics/okular.git
```

Se `upstream` nao existir, adicionar:

```bash
git remote add upstream https://invent.kde.org/graphics/okular.git
```

## Atualizar referencias

```bash
git fetch upstream
git fetch origin
git status -sb --untracked-files=all
```

Nao iniciar rebase com worktree suja. Se houver mudancas locais, finalize, committe ou guarde explicitamente antes.

## Criar branch limpa upstream

Descubra a branch principal do KDE:

```bash
git remote show upstream
```

Depois crie uma referencia limpa, ajustando `master`/`main` conforme o resultado:

```bash
git switch -C upstream-clean upstream/master
cmake --build <build-dir> --target okularpart -j "$(nproc)"
```

Essa branch serve para conferir se o upstream puro compila no ambiente local.

## Listar patches locais

Volte ao fork:

```bash
git switch main
git log --oneline upstream/master..main
git diff --stat upstream/master..main
```

Para comparar series antes/depois de um rebase:

```bash
git range-diff upstream/master...main upstream/master...<branch-rebased>
```

## Rebase em branch de trabalho

Nunca rebase diretamente sem uma branch recuperavel:

```bash
git switch main
git switch -c rebase-upstream-$(date +%Y%m%d)
git rebase upstream/master
```

Resolva conflitos por camada:

1. upstream KDE intacto quando o conflito nao toca extensoes locais;
2. preservar integracoes locais de IA, bookmarks e organizar paginas;
3. evitar reintroduzir placeholders quando ja houver comando real no helper;
4. rodar testes de helper depois de conflitos em `tools/`;
5. rodar build de `okularpart` depois de conflitos em `part/`, `core/`, `gui/` ou `generators/`.

## Validacao pos-rebase

```bash
git diff --check
/usr/bin/python3.14 tools/test_okular_native_bookmark_cross_device.py
cmake --build <build-dir> --target okularpart -j "$(nproc)"
ldd <build-dir>/bin/kf6/parts/okularpart.so | rg 'not found' || true
```

Depois de validado, testar manualmente:

- abrir PDF comum;
- abrir PDF com sumario;
- mover bookmark nativo por drag-and-drop;
- entrar e sair de `Organizar`;
- executar ao menos uma mutacao de pagina em copia descartavel;
- abrir dialogo de IA com provedor desativado, sem enviar conteudo.

## Finalizacao

Atualize:

- `OKULAR_AI_TRANSLATION_CHANGELOG.md`, com base upstream, conflitos e validacao;
- `~/SYSTEM_CHANGELOG.md` se o plugin instalado do sistema for atualizado.

Integre somente quando a branch rebased estiver mais confiavel que `main`:

```bash
git switch main
git merge --ff-only rebase-upstream-YYYYMMDD
git push origin main
```

Se `--ff-only` falhar, pare e revise o grafo antes de forcar qualquer coisa.
