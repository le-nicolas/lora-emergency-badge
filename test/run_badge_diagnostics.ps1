$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
Push-Location $projectRoot
try {
  $source = "test/host_test_badge_diagnostics.cpp"
  $runtime = "tools/hostsim/HostSim.cpp"
  $output = "test/host_test_badge_diagnostics.exe"
  & g++ -std=c++11 -Wall -Wextra -fpermissive -Itools/hostsim -Iinclude `
    $source $runtime -o $output
  if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
  }

  $failed = 0
  foreach ($scenario in @("bug1", "bug2", "bug3", "bug4", "bug5", "bug6", "bug7", "bug8", "bug9", "bug10", "bug11", "bug12", "bug13", "bug14", "bug15")) {
    & $output $scenario
    if ($LASTEXITCODE -ne 0) {
      $failed++
      Write-Output "FAIL diagnostic group: $scenario"
    } else {
      Write-Output "PASS diagnostic group: $scenario"
    }
  }

  if ($failed -ne 0) {
    Write-Output "SUMMARY: $failed diagnostic group(s) failed"
    exit 1
  }
  Write-Output "SUMMARY: all 15 diagnostic groups passed"
} finally {
  Pop-Location
}
