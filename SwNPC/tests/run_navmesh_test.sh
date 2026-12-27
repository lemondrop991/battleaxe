#!/bin/sh
# Run from SwNPC/. Needs any C++11 compiler.
set -e
R=thirdparty/recastnavigation
OUT="${TMPDIR:-/tmp}/swnpc_navmesh_test"
${CXX:-g++} -std=c++11 -O2 -I$R/Recast/Include -I$R/Detour/Include \
  tests/navmesh_test.cpp source/navmesh/NavMesh.cpp $R/Recast/Source/*.cpp $R/Detour/Source/*.cpp -o "$OUT"
"$OUT"
