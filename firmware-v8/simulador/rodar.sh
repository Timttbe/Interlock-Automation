#!/bin/sh
# Compila e roda o simulador: o firmware real das 3 placas numa rede simulada, com relógio,
# pinos e perda de pacotes controlados (ver sim.cpp para a lista de cenários).
#
# Precisa de um g++ com C++17 no PATH (MSYS2/MinGW).
#
# Uso, no Git Bash, na pasta firmware-v8:
#   sh simulador/rodar.sh          todos os cenários
#   sh simulador/rodar.sh 7 -v     só o cenário 7, mostrando o registro de eventos das placas
# Perfil de placa (pinos e níveis): o da placa nova, ou PERFIL=PERFIL_ESP32_DEVKIT_4CH na frente.
set -e
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
# Compila numa pasta sem acentos: o g++ do Windows se perde com caminhos como "Códigos".
TMP="${TMPDIR:-/tmp}/interlock-simulador"
rm -rf "$TMP"
mkdir -p "$TMP/proj"
cp -r "$RAIZ/src" "$RAIZ/include" "$RAIZ/config" "$TMP/proj/"
cp -r "$RAIZ/simulador/stubs" "$RAIZ/simulador/dispositivo.inc" "$RAIZ"/simulador/*.cpp "$TMP/"
cd "$TMP"

PERFIL="${PERFIL:-PERFIL_ESP32_32E_2CH}"
OPCOES="-std=gnu++17 -O1 -D$PERFIL -Istubs -Iproj/include -Iproj/config"
echo "Compilando ($PERFIL)..."
OBJS=""
for n in porteiro porteiro_r porta_a porta_a_r porta_b; do
  g++ $OPCOES -Wall -Wextra -Wno-unused-parameter -Iproj/src -c "dev_$n.cpp" -o "dev_$n.o"
  OBJS="$OBJS dev_$n.o"
done
g++ $OPCOES -Wall -c sim.cpp -o sim.o
g++ sim.o $OBJS -static -o simulador

if [ -n "$1" ]; then
  ./simulador "$@"
  exit $?
fi
N=$(./simulador)
FALHAS=0
i=0
while [ "$i" -lt "$N" ]; do
  ./simulador "$i" || FALHAS=$((FALHAS + 1))
  i=$((i + 1))
done
echo
if [ "$FALHAS" -eq 0 ]; then echo "Todos os $N cenários passaram."; else echo "$FALHAS de $N cenários com falha."; exit 1; fi
