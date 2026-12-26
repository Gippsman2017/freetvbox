param([Parameter(Mandatory)][string]$Script)

$Names = 'Open-EnvironmentKey', 'Send-EnvironmentChange', 'Test-PathEntry', 'Add-ToUserPath'
$Tokens = $null
$Errors = $null
$Ast = [Management.Automation.Language.Parser]::ParseFile((Resolve-Path $Script).ProviderPath, [ref]$Tokens, [ref]$Errors)
if ($Errors) { throw "$Script does not parse: $($Errors[0].Message)" }
foreach ($Name in $Names) {
  $Found = $Ast.Find({ param($Node) $Node -is [Management.Automation.Language.FunctionDefinitionAst] -and $Node.Name -eq $Name }.GetNewClosure(), $true)
  if (-not $Found) { throw "$Script has no function $Name." }
  . ([scriptblock]::Create($Found.Extent.Text))
}
