param([Parameter(Mandatory)][scriptblock]$NewKey, [Parameter(Mandatory)][scriptblock]$ReadKey)

$Folder = 'C:\Users\sam\AppData\Local\freetvbox'
$env:FTB_PATH_TEST = 'C:\Users\sam'
$Cases = @(
  @{Name = 'entries with % stay as they are'; Kind = 'ExpandString'; Before = '%FTB_PATH_TEST%\bin;C:\Tools'; After = "%FTB_PATH_TEST%\bin;C:\Tools;$Folder"; Added = $true}
  @{Name = 'a plain value keeps its kind'; Kind = 'String'; Before = 'C:\Tools;%FTB_PATH_TEST%\bin'; After = "C:\Tools;%FTB_PATH_TEST%\bin;$Folder"; Added = $true}
  @{Name = 'empty entries and a last ; stay'; Kind = 'ExpandString'; Before = 'C:\A;;C:\B;'; After = "C:\A;;C:\B;$Folder"; Added = $true}
  @{Name = 'an empty value'; Kind = 'ExpandString'; Before = ''; After = $Folder; Added = $true}
  @{Name = 'no value'; Kind = $null; Before = $null; After = $Folder; Added = $true}
  @{Name = 'our folder is there'; Kind = 'ExpandString'; Before = "%A%;$Folder;C:\B"; After = "%A%;$Folder;C:\B"; Added = $false}
  @{Name = 'our folder in other letters, with a last \'; Kind = 'String'; Before = $Folder.ToUpper() + '\'; After = $Folder.ToUpper() + '\'; Added = $false}
  @{Name = 'our folder written with %'; Kind = 'ExpandString'; Before = '%FTB_PATH_TEST%\AppData\Local\freetvbox'; After = '%FTB_PATH_TEST%\AppData\Local\freetvbox'; Added = $false}
)
$Failed = 0
foreach ($Case in $Cases) {
  $script:ChangesSent = 0
  $Key = & $NewKey $Case.Kind $Case.Before
  $Added = @(Add-ToUserPath $Folder $Key)
  $State = & $ReadKey $Key
  $Kind = if ($Case.Kind) { $Case.Kind } else { 'ExpandString' }
  $Right = $Added.Count -eq 1 -and $Added[0] -eq $Case.Added -and $State.Value -ceq $Case.After -and "$($State.Kind)" -eq $Kind -and
    $script:ChangesSent -eq [int]$Case.Added
  if ($Right) { Write-Output "ok: $($Case.Name)" } else {
    $Failed++
    Write-Output "FAILED: $($Case.Name): added=$Added kind=$($State.Kind) sent=$($script:ChangesSent) value=$($State.Value)"
  }
}
$Odd = & $NewKey 'MultiString' @('C:\A')
try { Add-ToUserPath $Folder $Odd | Out-Null; $Failed++; Write-Output 'FAILED: a value of another type was accepted' }
catch { Write-Output 'ok: a value of another type is left alone' }
if ($Failed) { throw "$Failed Path cases failed." }
Write-Output 'All Path cases passed.'
