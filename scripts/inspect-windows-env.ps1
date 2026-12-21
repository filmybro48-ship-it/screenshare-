# Read-only inspection of this PC for the iPhone mirroring project.
# Run in PowerShell:  powershell -ExecutionPolicy Bypass -File .\inspect-windows-env.ps1
# It changes nothing and sends nothing anywhere. It writes env-report.txt next to the script.

$out = Join-Path $PSScriptRoot 'env-report.txt'
function Section($t) { "`n=== $t ===" }

& {
  Section 'OS'
  Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version, BuildNumber, OSArchitecture | Format-List

  Section 'CPU'
  Get-CimInstance Win32_Processor | Select-Object Name, NumberOfCores, NumberOfLogicalProcessors, MaxClockSpeed | Format-List

  Section 'RAM'
  $os = Get-CimInstance Win32_OperatingSystem
  "Total GB : {0:N1}" -f ($os.TotalVisibleMemorySize/1MB)
  "Free  GB : {0:N1}" -f ($os.FreePhysicalMemory/1MB)
  Get-CimInstance Win32_PhysicalMemory | Select-Object Manufacturer, @{n='GB';e={$_.Capacity/1GB}}, Speed | Format-Table

  Section 'GPU'
  Get-CimInstance Win32_VideoController | Select-Object Name, DriverVersion, AdapterRAM | Format-List
  if (Get-Command nvidia-smi -ErrorAction SilentlyContinue) { nvidia-smi --query-gpu=name,driver_version,memory.total --format=csv }

  Section 'Disks'
  Get-PSDrive -PSProvider FileSystem | Select-Object Name, @{n='FreeGB';e={[math]::Round($_.Free/1GB,1)}}, @{n='UsedGB';e={[math]::Round($_.Used/1GB,1)}} | Format-Table
  Get-PhysicalDisk | Select-Object FriendlyName, MediaType, @{n='SizeGB';e={[math]::Round($_.Size/1GB)}} | Format-Table

  Section 'USB controllers'
  Get-PnpDevice -Class USB -ErrorAction SilentlyContinue | Where-Object { $_.FriendlyName -match 'Host Controller|Root Hub' } | Select-Object Status, FriendlyName | Format-Table -AutoSize

  Section 'Network adapters'
  Get-NetAdapter | Select-Object Name, InterfaceDescription, Status, LinkSpeed | Format-Table -AutoSize

  Section 'Apple device software (needed for USB mode)'
  Get-Service | Where-Object { $_.Name -match 'Apple Mobile Device|AppleMobileDevice' } | Select-Object Name, Status | Format-Table
  Get-Process -Name AppleMobileDeviceService -ErrorAction SilentlyContinue | Select-Object Name, Id | Format-Table
  Get-ItemProperty 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*' -ErrorAction SilentlyContinue |
    Where-Object { $_.DisplayName -match 'iTunes|Apple Mobile Device|Apple Devices' } | Select-Object DisplayName, DisplayVersion | Format-Table
  Get-AppxPackage -Name '*AppleInc*' -ErrorAction SilentlyContinue | Select-Object Name, Version | Format-Table
  "usbmuxd port 27015 listening: " + [bool](Get-NetTCPConnection -LocalPort 27015 -State Listen -ErrorAction SilentlyContinue)

  Section 'Dev tools'
  foreach ($c in 'git','dotnet','cmake','ffmpeg','msbuild') { "{0,-8}: {1}" -f $c, ((Get-Command $c -ErrorAction SilentlyContinue).Source) }
  if (Get-Command dotnet -ErrorAction SilentlyContinue) { dotnet --list-sdks }
} *>&1 | Tee-Object -FilePath $out

"`nSaved to $out"
