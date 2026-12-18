# Exercise only EvoBench controls. No file pickers or other applications.
param([Parameter(Mandatory)] [IntPtr] $Window)
$ErrorActionPreference = 'Stop'
if (-not ('EvoBenchTest.Controls' -as [type])) {
  Add-Type -Namespace EvoBenchTest -Name Controls -MemberDefinition @'
  [System.Runtime.InteropServices.DllImport("user32.dll")]
  public static extern System.IntPtr GetDlgItem(System.IntPtr hwnd, int id);
  [System.Runtime.InteropServices.DllImport("user32.dll")]
  public static extern bool IsWindowVisible(System.IntPtr hwnd);
  [System.Runtime.InteropServices.DllImport("user32.dll", ExactSpelling = true)]
  public static extern System.IntPtr SendMessageW(System.IntPtr hwnd, uint msg, System.IntPtr wp, System.IntPtr lp);
'@
}
function Test-ControlVisibility([int]$Id, [bool]$Visible) {
    $target = [EvoBenchTest.Controls]::GetDlgItem($Window, $Id)
    if ($target -eq [IntPtr]::Zero -or [EvoBenchTest.Controls]::IsWindowVisible($target) -ne $Visible) {
        throw "Unexpected state for control $Id"
    }
}
function Invoke-PageButton([int]$Id) {
    $target = [EvoBenchTest.Controls]::GetDlgItem($Window, $Id)
    if ($target -eq [IntPtr]::Zero) { throw "Missing button $Id" }
    [void][EvoBenchTest.Controls]::SendMessageW($target, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero)
}
Test-ControlVisibility 105 $true
Test-ControlVisibility 108 $false
Invoke-PageButton 102
Test-ControlVisibility 105 $false
Test-ControlVisibility 108 $true
Test-ControlVisibility 110 $true
Invoke-PageButton 108
Invoke-PageButton 103
Test-ControlVisibility 108 $false
Test-ControlVisibility 113 $true
Invoke-PageButton 101
Test-ControlVisibility 105 $true
Test-ControlVisibility 113 $false
Write-Host 'Window navigation, USB refresh and return to the initial view passed.'
