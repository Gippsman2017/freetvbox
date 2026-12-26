param([string]$Script = (Join-Path $PSScriptRoot '..\..\..\install.ps1'))

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'path-functions.ps1') $Script
function Send-EnvironmentChange { $script:ChangesSent++ }

$Root = 'Software\FreetvboxPathTest-' + [Guid]::NewGuid().ToString('N')
$Registry = [Microsoft.Win32.Registry]::CurrentUser

function Read-Path([string]$KeyPath) {
  $Key = $Registry.OpenSubKey($KeyPath)
  try { return @{Value = $Key.GetValue('Path', '', 'DoNotExpandEnvironmentNames'); Kind = $Key.GetValueKind('Path')} }
  finally { $Key.Dispose() }
}

function New-TestKey($Kind, $Value) {
  $KeyPath = "$Root\" + [Guid]::NewGuid().ToString('N')
  $Key = $Registry.CreateSubKey($KeyPath)
  if ($Kind -eq 'MultiString') { $Value = [string[]]$Value }
  if ($Kind) { $Key.SetValue('Path', $Value, $Kind) }
  $Key.Dispose()
  return $KeyPath
}

function Read-RealPath {
  $Key = $Registry.OpenSubKey('Environment')
  try {
    if (@($Key.GetValueNames()) -notcontains 'Path') { return 'none' }
    return "$($Key.GetValueKind('Path')) $($Key.GetValue('Path', '', 'DoNotExpandEnvironmentNames'))"
  } finally { $Key.Dispose() }
}

$RealBefore = Read-RealPath
try {
  . (Join-Path $PSScriptRoot 'path-cases.ps1') -NewKey { New-TestKey $args[0] $args[1] } -ReadKey { Read-Path $args[0] }
} finally {
  $Registry.DeleteSubKeyTree($Root, $false)
  if ((Read-RealPath) -cne $RealBefore) { throw 'The real user Path changed during the test.' }
  Write-Output 'The real user Path is unchanged.'
}
