Add-Type -AssemblyName Microsoft.VisualBasic
Add-Type -AssemblyName System.Windows.Forms

$proc = Get-Process UnrealEditor -ErrorAction SilentlyContinue | Select-Object -First 1
if ($proc) {
    [Microsoft.VisualBasic.Interaction]::AppActivate($proc.Id)
    Start-Sleep -Milliseconds 500
    [System.Windows.Forms.SendKeys]::SendWait("^%{F11}")
    Write-Host "Live Coding triggered"
} else {
    Write-Host "UE not running"
    exit 1
}
