# Carimba cada build com a data e a hora, para a página e o registro de boot mostrarem se um OTA
# trocou mesmo o firmware (__DATE__ e __TIME__ só mudam quando o arquivo que os usa é recompilado).
# Só nos dois arquivos que usam o carimbo: num define global, a hora nova recompilava o firmware inteiro
# (até o framework) a cada minuto, uns 100 s por build e por placa no OTA.
Import("env")
from datetime import datetime

env["CARIMBO"] = datetime.now().strftime("%Y-%m-%d %H:%M")  # release.py mostra o mesmo


def carimbar(env, node):
    definicoes = list(env.get("CPPDEFINES", [])) + [("FW_CARIMBO", env.StringifyMacro(env["CARIMBO"]))]
    return env.Object(node, CPPDEFINES=definicoes)


for arquivo in ("main.cpp", "web.cpp"):
    env.AddBuildMiddleware(carimbar, "*/src/" + arquivo)
