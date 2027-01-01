#requires -Version 5.1
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Solo lectura. No incluir el serial, los IMEI ni el contenido de bootargs.
[CmdletBinding()]
param([string]$Adb = 'adb', [int]$TransportId = 0)
$ErrorActionPreference = 'Stop'
$lines = @(& $Adb devices -l)
if ($LASTEXITCODE -ne 0) { throw 'Fallo al enumerar los dispositivos ADB.' }
$ids = @(
    foreach ($line in $lines) {
        if ($line -match '^\S+\s+device\s+' -and
            $line -match '\bmodel:SM_N9600\b' -and
            $line -match '\bdevice:crownqltechn\b' -and
            $line -match '\btransport_id:(\d+)\b') {
            $found = [int]$Matches[1]
            if (($TransportId -eq 0) -or ($found -eq $TransportId)) { $found }
        }
    }
)
if ($ids.Count -ne 1) {
    throw 'Se requiere un Note9 SM-N9600 crownqltechn autorizado. Si hay varios, usa -TransportId.'
}
$targetId = $ids[0]
function Read-Note9Value([string[]]$Command) {
    $value = & $Adb -t $targetId shell @Command
    if ($LASTEXITCODE -ne 0) { throw 'Se interrumpio la lectura del Note9.' }
    return ($value -join [Environment]::NewLine).Trim()
}
$info = [ordered]@{}
$expected = [ordered]@{
    'ro.product.model' = 'SM-N9600'
    'ro.product.device' = 'crownqltechn'
    'ro.board.platform' = 'sdm845'
}
foreach ($key in $expected.Keys) {
    $info[$key] = Read-Note9Value @('getprop',$key)
    if ($info[$key] -ne $expected[$key]) { throw "Equipo inesperado en $key" }
}
foreach ($key in @('ro.product.name','ro.hardware','ro.revision','ro.bootloader','ro.build.PDA',
                   'ro.build.version.release','ro.build.version.security_patch',
                   'ro.boot.flash.locked','ro.boot.verifiedbootstate','ro.boot.bootdevice')) {
    $info[$key] = Read-Note9Value @('getprop',$key)
}
$info['wm_size'] = (Read-Note9Value @('wm','size')) -split '\r?\n'
$info['memory_total'] = Read-Note9Value @('grep','MemTotal','/proc/meminfo')
$info['matches_fwc1'] = ($info['ro.build.PDA'] -eq 'N9600ZHU9FWC1')
$info | ConvertTo-Json
