# Carimba cada build com a data e a hora, para a página e o registro de boot mostrarem se um OTA
# trocou mesmo o firmware (__DATE__ e __TIME__ só mudam quando o arquivo que os usa é recompilado).
Import("env")
from datetime import datetime

env.Append(CPPDEFINES=[("FW_CARIMBO", env.StringifyMacro(datetime.now().strftime("%Y-%m-%d %H:%M")))])
