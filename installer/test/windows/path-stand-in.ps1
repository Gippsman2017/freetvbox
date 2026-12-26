param([Parameter(Mandatory)][string]$Script)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'path-functions.ps1') $Script
function Send-EnvironmentChange { $script:ChangesSent++ }

class StandInKey {
  [object]$Kind
  [object]$Value
  [string[]] GetValueNames() { if ($this.Kind) { return @('PATH') } else { return @() } }
  [object] GetValueKind([string]$Name) { return $this.Kind }
  [object] GetValue([string]$Name, [object]$Default, [string]$Options) {
    if (-not $this.Kind) { return $Default }
    if ($Options -eq 'DoNotExpandEnvironmentNames') { return $this.Value }
    return [Environment]::ExpandEnvironmentVariables($this.Value)
  }
  [void] SetValue([string]$Name, [object]$Text, [string]$NewKind) { $this.Value = $Text; $this.Kind = $NewKind }
  [void] Dispose() { }
}

$Keys = @{}
function Open-EnvironmentKey([string]$KeyPath) { return $Keys[$KeyPath] }

. (Join-Path $PSScriptRoot 'path-cases.ps1') -NewKey {
  $Name = [Guid]::NewGuid().ToString('N')
  $Keys[$Name] = [StandInKey]@{Kind = $args[0]; Value = $args[1]}
  $Name
} -ReadKey { @{Value = $Keys[$args[0]].Value; Kind = $Keys[$args[0]].Kind} }
