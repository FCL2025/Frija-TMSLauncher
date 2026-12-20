# Runs after every build. Brings Hook.ini in the MapleStory directory up to date with the one of the project:
# new keys and comments are added, every value that is already set there is kept.
# Only ASCII in this file: Windows PowerShell reads it with the system code page
param(
	[string]$Template = (Join-Path $PSScriptRoot 'Hook.ini'),
	[string]$GameDir
)
$ErrorActionPreference = 'Stop'

if (-not $GameDir) {
	# The same directory that F5 starts the client in
	$source = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '..\Launcher\Launcher.cpp'))
	$match = [regex]::Match($source, '(?m)^\s*#define\s+GAME_DIR\s+L"([^"]+)"')
	if (-not $match.Success) { throw 'GAME_DIR is missing in Launcher.cpp' }
	$GameDir = $match.Groups[1].Value.Replace('\\', '\')
}
if (-not [IO.Directory]::Exists($GameDir)) {
	Write-Output "Hook.ini: $GameDir does not exist, nothing to update"
	exit 0
}
$target = Join-Path $GameDir 'Hook.ini'

# UTF-8, or the system code page like Utf8ToAnsi in Config.cpp
function Read-IniText([string]$path) {
	$bytes = [IO.File]::ReadAllBytes($path)
	try {
		$text = (New-Object Text.UTF8Encoding($false, $true)).GetString($bytes)
	} catch {
		$ansi = [Globalization.CultureInfo]::InstalledUICulture.TextInfo.ANSICodePage
		$text = [Text.Encoding]::GetEncoding($ansi).GetString($bytes)
	}
	return $text.TrimStart([char]0xFEFF)
}

# The key of a line, or nothing for a comment or a section. The same rules as Config::Load
function Get-IniKey([string]$line) {
	$line = $line.Trim()
	$equal = $line.IndexOf('=')
	if ($equal -lt 1 -or ';#['.Contains($line.Substring(0, 1))) { return $null }
	return $line.Substring(0, $equal).Trim()
}

$lines = (Read-IniText $Template).TrimEnd() -split '\r?\n'
$old = $null
if ([IO.File]::Exists($target)) {
	$old = Read-IniText $target
	$values = New-Object 'Collections.Specialized.OrderedDictionary' ([StringComparer]::OrdinalIgnoreCase)
	foreach ($line in $old -split '\r?\n') {
		$key = Get-IniKey $line
		if (-not $key) { continue }
		$value = $line.Substring($line.IndexOf('=') + 1).Trim()
		# An empty value is ignored by Config::Load, so it doesn't replace an earlier one
		if ($value -or -not $values.Contains($key)) { $values[$key] = $value }
	}
	$lines = @(foreach ($line in $lines) {
		$key = Get-IniKey $line
		if ($key -and $values.Contains($key)) {
			"$key=$($values[$key])"
			$values.Remove($key)
		} else {
			$line
		}
	})
	# Keys that the project doesn't have, such as those of a newer version
	foreach ($key in $values.Keys) { $lines += "$key=$($values[$key])" }
}
$new = ($lines -join "`r`n") + "`r`n"
if ($new -ceq $old) {
	Write-Output "Hook.ini: $target is up to date"
	exit 0
}
[IO.File]::WriteAllText($target, $new, (New-Object Text.UTF8Encoding($false)))
Write-Output "Hook.ini: updated $target, existing values are kept"
