# Testes no PC: põe a biblioteca do C++ dentro do programa de teste (-static). Sem isso, no Windows
# ele usa a libstdc++ que estiver no PATH, que pode ser de outro compilador (ex.: a de algum
# software de CLP ou IHM) e não fechar com a do gcc que compilou os testes.
Import("env")

env.Append(LINKFLAGS=["-static"])
