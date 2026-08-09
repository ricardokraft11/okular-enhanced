# Segurança e privacidade

Este documento descreve a superfície de privacidade das extensões deste fork e o procedimento para reportar vulnerabilidades.

## Reporte responsável

Não publique inicialmente uma issue com uma vulnerabilidade que possa expor documentos, credenciais ou permitir corrupção silenciosa de PDFs. Use o recurso **Security → Report a vulnerability** do repositório no GitHub. Inclua apenas a reprodução mínima e remova documentos privados, chaves, tokens e históricos de conversa.

## O que pode ser enviado a provedores externos

Quando o usuário abre uma conversa de IA e envia uma pergunta, o Okular monta um prompt com:

- instrucoes de uso do assistente;
- pergunta digitada pelo usuario;
- historico recente da conversa naquela janela;
- contexto textual extraido do PDF, limitado pelas configuracoes de entrada maxima;
- metadados de preparo do contexto, como pagina atual, quantidade aproximada de paginas/caracteres/tokens e indicacao de truncamento.

O texto do PDF so e enviado quando o usuario aciona uma conversa/pergunta. Abrir o PDF, navegar, organizar paginas, criar bookmarks ou usar anotacoes nao envia conteudo para IA por si so.

## Provedores ativos

Estado atual da implementacao:

- ChatGPT/OpenAI: chamada real via `https://api.openai.com/v1/responses` quando o provedor esta habilitado e ha chave salva.
- Gemini/Google: chamada real via `https://generativelanguage.googleapis.com/v1beta/models/<modelo>:generateContent` quando o provedor esta habilitado e ha chave salva.
- Claude/Anthropic: aparece na configuracao e na UI, mas permanece sem chamada real nesta etapa.

Provedores ficam desativados por padrao ate configuracao explicita em `Configurar APIs`.

## Onde ficam configuracoes e chaves

Configuracoes nao secretas usam o arquivo KDE:

```text
okular-ai-apisrc
```

Nesse arquivo ficam flags como provedor habilitado, modelo escolhido, limites de tokens, `HasApiKey` e `CacheContextText`.

Chaves de API devem ficar no KWallet, na pasta:

```text
Okular AI APIs
```

As entradas seguem o padrao:

```text
<provider-id>/api-key
```

Exemplos: `chatgpt/api-key`, `gemini/api-key`.

Se KWallet estiver indisponivel, o fork deve avisar e nao gravar chave em texto puro.

Fluxo seguro quando o KWallet ainda não está pronto:

1. Abra o KWallet Manager/Plasma Wallet e crie ou desbloqueie a carteira de rede padrão.
2. Volte a `Configurar APIs`, cole a chave do provedor e confirme.
3. Verifique se `okular-ai-apisrc` marcou apenas `HasApiKey=true`; a chave em si deve ficar em `Okular AI APIs/<provider-id>/api-key` dentro do KWallet.
4. Se o KWallet continuar indisponível, deixe o provedor desativado ou use `Resumo local do PDF`. Não grave chaves em arquivos de configuração, scripts, fixtures ou changelogs.

O provedor Claude/Anthropic é planejado nesta etapa: ele aparece na interface para manter o desenho de produto, mas ainda não tem chamada real de API. ChatGPT/OpenAI e Gemini/Google são os provedores externos atualmente ativos.

## Cache textual local

O cache de contexto fica desativado por padrao. Quando `CacheContextText=true`, o Okular grava o contexto textual preparado em:

```text
~/.cache/okular-ai-context/
```

O cache usa arquivos JSON com permissao restrita ao usuario. Ele pode conter texto extraido do PDF e deve ser tratado como sensivel.

Por padrão, `Configurar APIs` habilita purga automática dos dados locais de IA com estes limites:

- idade máxima: 30 dias;
- tamanho máximo somado: 100 MiB.

A purga cobre o cache textual e o histórico local de conversa, removendo primeiro arquivos antigos e depois os mais antigos até respeitar o limite de tamanho. O usuário pode ajustar ou desativar isso em `Configurar APIs -> Privacidade local`.

Para limpar pelo app:

```text
Configurar APIs -> Limpar cache textual agora
```

Para limpar manualmente:

```bash
rm -rf ~/.cache/okular-ai-context
```

## Historico local de conversa

Conversas sao persistidas localmente em:

```text
~/.local/share/okular-ai-chat/
```

Esses JSONs podem conter perguntas, respostas e trechos enviados ao modelo. Nao devem ser commitados, copiados para logs publicos ou usados como fixture sem redacao.

Limpeza manual:

```bash
rm -rf ~/.local/share/okular-ai-chat
```

Para leitura sem envio externo, use `Resumo local do PDF`. Esse modo não usa provedor, KWallet ou rede; ele apenas mostra o contexto/resumo produzido localmente. Ainda assim, o texto exibido pode ser sensível e deve receber o mesmo cuidado de logs e screenshots.

## Logs e changelogs

Nunca registrar em `OKULAR_AI_TRANSLATION_CHANGELOG.md`, `~/SYSTEM_CHANGELOG.md`, issues ou commits:

- chaves de API;
- respostas completas de provedores quando contiverem texto sensivel;
- caminhos ou nomes de documentos confidenciais sem necessidade;
- conteudo bruto de PDFs privados.

Registre apenas comportamento, comandos, hashes, arquivos de codigo tocados e mensagens de erro redigidas.

## Mutacoes de PDF

O modo `Organizar paginas` usa `tools/okular-native-bookmark` para mutacoes com `pikepdf`. O modo `Editar PDF` usa o helper separado `tools/okular-pdf-edit` para aplicar overlays editaveis via `pikepdf` e `Pillow`. Antes de mutar um PDF local pela UI, o fork preserva uma copia temporaria do original no cache do Okular e integra isso ao fluxo `Salvar` / `Descartar`. Operacoes como `Dividir` e `Extrair` escrevem novos arquivos e nao alteram o PDF de origem.

Arquivos protegidos por senha, PDFs remotos, arquivos sem permissao de escrita e paths nao locais devem falhar com mensagem honesta, nao com mutacao parcial.

A fase atual de `Editar PDF` adiciona texto, formas, imagens, whiteout e tarjas visuais como novo conteudo sobre a pagina. O usuario pode mover, redimensionar e estilizar esses overlays, mas eles continuam sendo conteudo novo sobreposto ao PDF original. A tarja nao deve ser descrita como redaction segura enquanto o conteudo subjacente ainda nao for removido do PDF.

A UI agora sinaliza a ferramenta como tarja visual e avisa ao usuário quando ela é selecionada/criada. Redaction real continua sendo uma tarefa separada: deve remover o conteúdo subjacente e, idealmente, validar que texto/objetos cobertos não permanecem extraíveis.

As fontes escolhidas na UI sao mapeadas pelo helper para fontes PDF padrao controladas, como Helvetica, Times e Courier. O helper ainda nao embute fontes arbitrarias do sistema, o que evita uma nova superficie de arquivos de fonte externos nesta fase, mas tambem significa que fidelidade tipografica perfeita nao deve ser prometida.
