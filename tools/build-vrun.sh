#!/bin/sh
# usage: build-vrun.sh <path to ComputerSoftware> <output binary>
CS=$1; OUT=$2; C=$CS/DesktopEmulator/ConsoleLogic
mkdir -p "$(dirname "$OUT")"
g++ -std=c++17 -w -O1 -I"$C" -I"$CS" -I"$CS/DesktopEmulator" -I"$CS/DesktopEmulator/DesktopInfrastructure" \
  "$(dirname "$0")/vrun.cpp" $C/*.cpp -o "$OUT"
