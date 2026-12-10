# Monta as páginas da placa a partir de src/pagina_*.h e grava cada uma comprimida (gzip) em
# $BUILD_DIR/paginas_gz.h. O firmware manda a página já comprimida (cabeçalho Content-Encoding com
# gzip): ocupa menos flash e chega mais rápido no celular.
#
# As partes ficam em src/pagina_*.h, como textos R"x(...)x" do C++, para o servidor de teste
# (simulador/paginas/montar.js) montar as mesmas páginas no PC. A ordem das partes é a mesma lá.
Import("env")

import gzip
import re
from pathlib import Path

raiz = Path(env.subst("$PROJECT_DIR"))
src = raiz / "src"
pasta = Path(env.subst("$BUILD_DIR"))
pasta.mkdir(parents=True, exist_ok=True)


def versao():
    for nome, valor in [d if isinstance(d, tuple) else (d, None) for d in env.get("CPPDEFINES", [])]:
        if nome == "FW_VERSAO":
            return str(valor).strip('\\"')
    m = re.search(r'FW_VERSAO=\\"([^\\"]+)\\"', (raiz / "platformio.ini").read_text(encoding="utf-8"))
    return m.group(1) if m else "dev"


def ler_expressao(texto, i, ver):
    """Junta os textos depois do '=' até o ';': R"x(...)x", "..." e a macro FW_VERSAO."""
    valor = []
    while True:
        while texto[i].isspace():
            i += 1
        if texto[i] == ";":
            return "".join(valor)
        if texto.startswith('R"', i):
            abre = texto.index("(", i)
            delim = ")" + texto[i + 2:abre] + '"'
            fecha = texto.index(delim, abre)
            valor.append(texto[abre + 1:fecha])
            i = fecha + len(delim)
        elif texto[i] == '"':
            j = i + 1
            while texto[j] != '"':
                j += 2 if texto[j] == "\\" else 1
            valor.append(re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)),
                                texto[i + 1:j]))
            i = j + 1
        elif texto.startswith("FW_VERSAO", i):
            valor.append(ver)
            i += len("FW_VERSAO")
        else:
            raise ValueError("paginas.py: não entendi o texto perto de: " + texto[i:i + 40])


def gerar():
    ver = versao()
    partes = {}
    for arq in sorted(src.glob("pagina_*.h")):
        texto = arq.read_text(encoding="utf-8")
        for m in re.finditer(r"static const char (\w+)\[\] = ", texto):
            partes[m.group(1)] = ler_expressao(texto, m.end(), ver)

    def pagina(corpo, js):
        nomes = ["PAGINA_INICIO", "CSS_COMUM", "PAGINA_CABECALHO", corpo, "SECOES_COMUNS", "PAGINA_SCRIPT",
                 "JS_COMUM", js, "PAGINA_FIM"]
        faltando = [n for n in nomes if n not in partes]
        if faltando:
            raise ValueError("paginas.py: partes não encontradas: " + ", ".join(faltando))
        return "".join(partes[n] for n in nomes)

    paginas = {
        "PORTARIA": pagina("CORPO_PORTEIRO", "JS_PORTEIRO"),
        "PORTA": pagina("CORPO_PORTA", "JS_PORTA"),
        "INICIAL": pagina("CORPO_INICIAL", "JS_INICIAL"),
    }
    linhas = ["#pragma once", "// Gerado por scripts/paginas.py a partir de src/pagina_*.h. Não edite.",
              "#include <stddef.h>", "#include <stdint.h>", ""]
    resumo = []
    for nome, html in paginas.items():
        bruto = html.encode("utf-8")
        comprimido = gzip.compress(bruto, compresslevel=9, mtime=0)
        resumo.append(f"{nome.lower()} {len(bruto)} -> {len(comprimido)} bytes")
        linhas.append(f"static const uint8_t PAGINA_{nome}_GZ[] = {{")
        for k in range(0, len(comprimido), 24):
            linhas.append("  " + ",".join(f"0x{b:02x}" for b in comprimido[k:k + 24]) + ",")
        linhas.append("};")
        linhas.append("")
    conteudo = "\n".join(linhas)
    destino = pasta / "paginas_gz.h"
    # Só reescreve se mudou: assim o build não recompila a parte web à toa.
    if not destino.exists() or destino.read_text(encoding="utf-8") != conteudo:
        destino.write_text(conteudo, encoding="utf-8")
    print("paginas.py: " + "; ".join(resumo))


gerar()
env.Append(CPPPATH=[str(pasta)])
