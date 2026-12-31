param(
	[Parameter(Mandatory = $true)][string]$ProjectDir,
	[Parameter(Mandatory = $true)][string]$BuildId
)

$ErrorActionPreference = "Stop"
$ProjectDir = $ProjectDir.TrimEnd('\', '/')

function Write-ModulesFile {
	param(
		[string]$Path,
		[hashtable]$Modules
	)
	$dir = Split-Path -Parent $Path
	if (-not (Test-Path $dir)) {
		New-Item -ItemType Directory -Path $dir -Force | Out-Null
	}

	foreach ($name in $Modules.Keys) {
		$dll = Join-Path $dir $Modules[$name]
		if (-not (Test-Path $dll)) {
			Write-Error "Missing required DLL for module '$name': $dll"
		}
	}

	$lines = @()
	$lines += "{"
	$lines += "`t`"BuildId`": `"$BuildId`","
	$lines += "`t`"Modules`": "
	$lines += "`t{"
	$keys = @($Modules.Keys | Sort-Object)
	for ($i = 0; $i -lt $keys.Count; $i++) {
		$k = $keys[$i]
		$comma = if ($i -lt $keys.Count - 1) { "," } else { "" }
		$lines += "`t`t`"$k`": `"$($Modules[$k])`"$comma"
	}
	$lines += "`t}"
	$lines += "}"
	$utf8NoBom = New-Object System.Text.UTF8Encoding $false
	[System.IO.File]::WriteAllLines($Path, $lines, $utf8NoBom)
	Write-Host "  Wrote $Path"
}

Write-ModulesFile -Path (Join-Path $ProjectDir "Binaries\Win64\UnrealEditor.modules") -Modules @{
	gameBase       = "UnrealEditor-gameBase.dll"
	gameBaseEditor = "UnrealEditor-gameBaseEditor.dll"
}

Write-ModulesFile -Path (Join-Path $ProjectDir "Plugins\AIUEBridge\Binaries\Win64\UnrealEditor.modules") -Modules @{
	AIUEBridge = "UnrealEditor-AIUEBridge.dll"
}

Write-ModulesFile -Path (Join-Path $ProjectDir "Plugins\BlueprintWebSocket_5.3\Binaries\Win64\UnrealEditor.modules") -Modules @{
	BlueprintWebSocket = "UnrealEditor-BlueprintWebSocket.dll"
}

Write-ModulesFile -Path (Join-Path $ProjectDir "Plugins\CesiumVegetation\Binaries\Win64\UnrealEditor.modules") -Modules @{
	CesiumVegetation       = "UnrealEditor-CesiumVegetation.dll"
	CesiumVegetationEditor = "UnrealEditor-CesiumVegetationEditor.dll"
}


Write-ModulesFile -Path (Join-Path $ProjectDir "Plugins\CesiumBuildingGenerator\Binaries\Win64\UnrealEditor.modules") -Modules @{
	CesiumBuildingGenerator       = "UnrealEditor-CesiumBuildingGenerator.dll"
	CesiumBuildingGeneratorEditor = "UnrealEditor-CesiumBuildingGeneratorEditor.dll"
}
Write-Host "All UnrealEditor.modules rewritten with BuildId=$BuildId"
exit 0
