# Bluetooth-Diagnose fuer ErgoWattControl / ErgoBridge (Windows PowerShell 5.1)
# Fuehrt dieselben Windows-Bluetooth-Aufrufe aus wie die App und zeigt, welcher scheitert.
# Aufruf:  powershell -ExecutionPolicy Bypass -File tools\bt-diagnose.ps1   (Windows PowerShell 5.1, not pwsh 7)

Add-Type -AssemblyName System.Runtime.WindowsRuntime
$asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() |
    Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
                   $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
function Await($op, [Type]$type) {
    $t = $asTask.MakeGenericMethod($type).Invoke($null, @($op))
    $t.Wait(10000) | Out-Null
    $t.Result
}
function Step($name, [scriptblock]$code) {
    try { $r = & $code; Write-Host ("OK    {0}: {1}" -f $name, $r) -ForegroundColor Green }
    catch { Write-Host ("FEHLER {0}: {1} (HRESULT 0x{2:X8})" -f $name, $_.Exception.InnerException.Message + $_.Exception.Message, $_.Exception.HResult) -ForegroundColor Red }
}

$null = [Windows.Devices.Bluetooth.BluetoothAdapter, Windows.Devices.Bluetooth, ContentType = WindowsRuntime]
$null = [Windows.Devices.Radios.Radio, Windows.System.Devices, ContentType = WindowsRuntime]
$null = [Windows.Devices.Enumeration.DeviceInformation, Windows.Devices.Enumeration, ContentType = WindowsRuntime]

Write-Host "== Bluetooth-Adapter ==" -ForegroundColor Cyan
$adapter = $null
Step "Adapter holen" { $script:adapter = Await ([Windows.Devices.Bluetooth.BluetoothAdapter]::GetDefaultAsync()) ([Windows.Devices.Bluetooth.BluetoothAdapter]); if ($script:adapter) { "gefunden" } else { throw "kein Adapter" } }
if ($adapter) {
    Step "Adresse" { '{0:X12}' -f $adapter.BluetoothAddress }
    Step "Bluetooth LE" { $adapter.IsLowEnergySupported }
    Step "Central-Rolle" { $adapter.IsCentralRoleSupported }
    Step "Funk" { $radio = Await ($adapter.GetRadioAsync()) ([Windows.Devices.Radios.Radio]); "$($radio.Name): $($radio.State)" }
}

Write-Host "== Bluetooth-Hardware im Geraete-Manager ==" -ForegroundColor Cyan
Get-PnpDevice -Class Bluetooth -PresentOnly | Where-Object { $_.FriendlyName -notmatch 'Enumerator|RFCOMM|LE Generic|Service' } |
    Format-Table Status, FriendlyName -AutoSize | Out-String | Write-Host

Write-Host "== Bekannte BLE-Geraete mit 'Ergo' ==" -ForegroundColor Cyan
Step "Suche" {
    $sel = [Windows.Devices.Bluetooth.BluetoothLEDevice]::GetDeviceSelectorFromDeviceName("ErgoBridge")
    $list = Await ([Windows.Devices.Enumeration.DeviceInformation]::FindAllAsync($sel)) ([Windows.Devices.Enumeration.DeviceInformationCollection])
    "$($list.Count) Eintrag/Eintraege " + (($list | ForEach-Object { "$($_.Name) [gekoppelt: $($_.Pairing.IsPaired)]" }) -join '; ')
}

Write-Host "== Letzte Eintraege im ErgoWattControl-Log ==" -ForegroundColor Cyan
Get-Content "$env:APPDATA\ErgoWattControl\ErgoWattControl.log" -Tail 6 -ErrorAction SilentlyContinue | Write-Host
