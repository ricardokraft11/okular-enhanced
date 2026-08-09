# Contribuindo

Este fork é experimental e altera caminhos sensíveis de leitura e gravação de PDFs. Contribuições devem privilegiar escopo pequeno, comportamento reproduzível e validação explícita.

## Antes de abrir uma issue

1. Confirme que o problema pertence às extensões deste fork, e não ao Okular upstream.
2. Reproduza com a versão mais recente de `main`.
3. Use, quando possível, um PDF sintético mínimo e redistribuível.
4. Remova nomes, metadados e conteúdo confidencial de logs e imagens.
5. Informe distribuição, versão do Qt/KDE Frameworks, backend PDF e passos exatos.

## Pull requests

- Crie uma branch curta a partir de `main`.
- Não misture refatorações amplas com correções comportamentais.
- Preserve os cabeçalhos SPDX e o estilo do código upstream.
- Mantenha mutações de PDF nos helpers Python quando isso permitir teste isolado e validação antes da escrita.
- Acrescente regressão automatizada para novos comportamentos sempre que possível.
- Atualize a documentação pública quando mudar interface, requisitos, limitações ou protocolo helper/C++.

## Validação mínima

Escolha os testes da camada afetada em [TEST_MATRIX.md](TEST_MATRIX.md). Antes de enviar:

```bash
git diff --check
/usr/bin/python tools/test_okular_native_bookmark_cross_device.py
/usr/bin/python tools/test_okular_pdf_edit.py
cmake --build build --target okularpart pdfeditmodeltest aicontexttest -j "$(nproc)"
QT_QPA_PLATFORM=offscreen build/bin/pdfeditmodeltest
QT_QPA_PLATFORM=offscreen build/bin/aicontexttest
```

Mudanças que alteram a renderização ou persistência de PDFs devem incluir uma fixture sintética e, quando aplicável, Render Diff Test e verificação estrutural (`qpdf --check`/CSI).

## Segurança e privacidade

Não inclua em commits, issues, fixtures ou screenshots:

- chaves de API, tokens, cookies ou credenciais;
- conteúdo de documentos privados;
- históricos locais de conversa com IA;
- caminhos ou metadados pessoais sem necessidade.

Vulnerabilidades não devem ser publicadas inicialmente em issue. Siga [SECURITY.md](SECURITY.md).
