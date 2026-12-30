$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
Push-Location $projectRoot
try {
  & g++ -std=c++11 -Wall -Wextra -fpermissive -Itools/hostsim -Iinclude `
    test/host_test_gateway.cpp tools/hostsim/HostSim.cpp -o test/host_test_gateway.exe
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  & test/host_test_gateway.exe
  exit $LASTEXITCODE
} finally {
  Pop-Location
}
