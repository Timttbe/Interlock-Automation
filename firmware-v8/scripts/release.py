# Depois de cada build: versão, tamanho do firmware.bin, folga no slot de aplicação e SHA-256, em
# $BUILD_DIR/release.txt e no terminal. Acima de 90% do slot, avisa: é hora de decidir o que tirar
# antes que a próxima funcionalidade não caiba (e o OTA pare de funcionar).
#
# No terminal sai sem acentos: o terminal do Windows nem sempre mostra UTF-8 direito.
Import("env")

import hashlib
from pathlib import Path


def tamanho_app():
    tabela = Path(env.subst("$PROJECT_DIR")) / env.GetProjectOption("board_build.partitions", "")
    maior = 0
    for linha in tabela.read_text(encoding="utf-8").splitlines():
        campos = [c.strip() for c in linha.split("#")[0].split(",")]
        if len(campos) >= 5 and campos[1] == "app":
            maior = max(maior, int(campos[4], 0))
    return maior


def definicao(nome):
    for d in env.get("CPPDEFINES", []):
        if isinstance(d, (tuple, list)) and len(d) == 2 and d[0] == nome:
            return str(d[1]).strip('\\"')
    return "?"


def relatorio(source, target, env):
    binario = Path(env.subst("$BUILD_DIR/${PROGNAME}.bin"))
    if not binario.exists():
        return
    dados = binario.read_bytes()
    slot = tamanho_app()
    uso = 100.0 * len(dados) / slot if slot else 0
    sha = hashlib.sha256(dados).hexdigest()
    ambiente = env.subst("$PIOENV")
    versao, carimbo = definicao("FW_VERSAO"), definicao("FW_CARIMBO")
    (binario.parent / "release.txt").write_text("\n".join([
        f"Interlock {ambiente}, firmware {versao} ({carimbo})",
        f"firmware.bin: {len(dados)} bytes ({len(dados) / 1024:.0f} KiB)",
        f"slot de aplicação: {slot} bytes, uso {uso:.1f}%, folga {slot - len(dados)} bytes",
        f"SHA-256: {sha}",
        "",
    ]), encoding="utf-8")
    print(f"Interlock {ambiente}, firmware {versao} ({carimbo})")
    print(f"firmware.bin: {len(dados)} bytes, {uso:.1f}% do slot do app ({slot // 1024} KiB), "
          f"folga {(slot - len(dados)) // 1024} KiB")
    print(f"SHA-256: {sha}")
    print(f"Arquivos em {binario.parent}")
    if uso > 90:
        print("AVISO: o firmware passou de 90% do slot do app. Ver README (tamanho do firmware).")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", env.VerboseAction(relatorio, "Gerando release.txt"))
