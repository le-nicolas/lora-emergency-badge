$ErrorActionPreference = 'Stop'

g++ -std=c++11 -Wall -Wextra test/host_test_protocol.cpp -o test/host_test_protocol.exe
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

$testOutput = & .\test\host_test_protocol.exe
$testExitCode = $LASTEXITCODE
Write-Output $testOutput
Write-Output "host_test_protocol exit code: $testExitCode"
exit $testExitCode
