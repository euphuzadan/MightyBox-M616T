$FreetvboxReleases = if ($env:FREETVBOX_RELEASES) { $env:FREETVBOX_RELEASES } else { 'https://github.com/euphuzadan/MightyBox-M616T/releases' }

$FreetvboxDefaultCommand = 'install'

function Install-Freetvbox {
  if ($ExecutionContext.SessionState.LanguageMode -ne 'FullLanguage') {
    Write-Host ''
    Write-Host 'Stopped: PowerShell on this PC is in a restricted mode, so this command cannot run.' -ForegroundColor Red
    Write-Host 'What to do: Use a PC that your workplace or school does not manage, or a Mac.'
    return
  }
  $Arguments = @($args)
  if ($FreetvboxDefaultCommand -eq 'uninstall' -and ($Arguments.Count -eq 0 -or $Arguments[0] -ne 'uninstall')) {
    $Arguments = @('uninstall') + $Arguments
  }
  $Updating = $Arguments.Count -gt 0 -and $Arguments[0] -eq 'update'
  $Removing = $Arguments.Count -gt 0 -and $Arguments[0] -eq 'uninstall'
  $RunName = if ($Removing) { 'uninstaller' } else { 'installer' }
  $NothingDone = if ($Removing) { 'nothing was changed' } else { 'nothing was installed' }
  $PageCommand = if ($Removing) { 'uninstall' } else { 'install' }
  $ErrorActionPreference = 'Stop'
  $ProgressPreference = 'SilentlyContinue'
  $SumsAsset = 'freetvbox-installer-SHA256SUMS.txt'
  $SignatureAsset = "$SumsAsset.sig"
  $ScriptAsset = 'install.ps1'
  $InstallerKeyModulus = ''
  $InstallerKeyExponent = ''
  $Version = "$env:FREETVBOX_VERSION".TrimStart('v')
  $ProgramFolder = Join-Path $env:LOCALAPPDATA 'freetvbox'
  $ProgramName = 'freetvbox-installer.exe'
  if (-not $InstallerKeyModulus -or -not $InstallerKeyExponent) {
    throw 'This MightyBox source preview has no signing key. No signed installer is available.'
  }
  $FirstWindows11Build = 22000

  function Stop-Install([string]$Message, [string]$Advice) {
    Write-Host ''
    Write-Host "Stopped: $Message" -ForegroundColor Red
    if ($Advice) { Write-Host "What to do: $Advice" }
    throw "Freetvbox $RunName stopped."
  }

  function Get-ReleaseUrl([string]$Asset) {
    if ($ReleaseVersion -and $ReleaseVersion -ne 'unknown') { return "$FreetvboxReleases/download/v$ReleaseVersion/$Asset" }
    return "$FreetvboxReleases/latest/download/$Asset"
  }

  function Get-Asset {
    if (-not [Environment]::Is64BitOperatingSystem) {
      Stop-Install 'This version of Windows is 32-bit, which is not supported.' 'Use a PC with 64-bit Windows 10 or 11.'
    }
    $Processors = @($env:PROCESSOR_ARCHITECTURE, $env:PROCESSOR_ARCHITEW6432)
    if ($Processors -contains 'ARM64' -and [Environment]::OSVersion.Version.Build -lt $FirstWindows11Build) {
      Stop-Install "This PC has an ARM processor with Windows 10, which cannot run the $RunName." 'Update the PC to Windows 11, or use another computer.'
    }
    return 'freetvbox-installer-windows-x64.exe'
  }

  function Save-Download([string]$Url, [string]$Path) {
    try {
      Invoke-WebRequest -Uri $Url -OutFile $Path -UseBasicParsing
    } catch {
      $Status = try { [int]$_.Exception.Response.StatusCode } catch { 0 }
      if ($Status -eq 404) {
        Stop-Install "The $RunName file was not found at $Url" 'Check the version number, or ask the person who sent you this command.'
      }
      Stop-Install 'The download did not work.' 'Check this PC is online, then run the command again.'
    }
  }

  function Resolve-ReleaseVersion {
    if ($Version) { return $Version }
    try {
      $Request = [Net.HttpWebRequest]::Create("$FreetvboxReleases/latest")
      $Request.AllowAutoRedirect = $false
      $Request.Method = 'HEAD'
      $Response = $Request.GetResponse()
      $Location = $Response.Headers['Location']
      $Response.Close()
      $Tag = ($Location -split '/')[-1]
      if ($Tag -match '^v\d') { return $Tag.TrimStart('v') }
    } catch { }
    return 'unknown'
  }

  function Assert-Signature([string]$Sums, [string]$Signature) {
    $Key = New-Object Security.Cryptography.RSAParameters
    $Key.Modulus = [Convert]::FromBase64String($InstallerKeyModulus)
    $Key.Exponent = [Convert]::FromBase64String($InstallerKeyExponent)
    $Rsa = New-Object Security.Cryptography.RSACryptoServiceProvider
    $Rsa.ImportParameters($Key)
    $Valid = $Rsa.VerifyData([IO.File]::ReadAllBytes($Sums), [IO.File]::ReadAllBytes($Signature),
      [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    if (-not $Valid) {
      Stop-Install "The release signature does not match, so $NothingDone." 'Do not use this download. Ask the person who sent you this command.'
    }
  }

  function Get-SignedVersion([string]$Sums) {
    $Line = [IO.File]::ReadAllLines($Sums) | Where-Object { $_ -match '^# Freetvbox (\d+\.\d+\.\d+)$' } | Select-Object -First 1
    if (-not $Line) {
      Stop-Install 'The release does not name its version.' 'Try again later, or ask the person who sent you this command.'
    }
    return ($Line -split ' ')[-1]
  }

  function Assert-ReleaseVersion([string]$Signed) {
    if ($Signed -ne $ReleaseVersion) {
      Stop-Install "The release files are for version $Signed, not $ReleaseVersion." 'Run the command again. If it happens again, ask the person who sent you this command.'
    }
    if (-not $Updating -or $Version) { return }
    $Installed = Get-Content -Path (Join-Path $ProgramFolder 'version.txt') -ErrorAction SilentlyContinue | Select-Object -First 1
    if ("$Installed" -notmatch '^\d+\.\d+\.\d+$') { return }
    if ([version]$Signed -lt [version]$Installed) {
      Stop-Install "The release ($Signed) is older than the installed version ($Installed), so nothing was installed." 'Run the command again later, or ask the person who sent you this command.'
    }
  }

  function Get-Sha256([string]$Path) {
    $Hasher = [Security.Cryptography.SHA256]::Create()
    $Stream = [IO.File]::OpenRead($Path)
    try { return [BitConverter]::ToString($Hasher.ComputeHash($Stream)).Replace('-', '').ToLower() }
    finally { $Stream.Dispose(); $Hasher.Dispose() }
  }

  function Assert-Download([string]$Sums, [string]$Folder, [string]$Name) {
    $Expected = [IO.File]::ReadAllLines($Sums) | ForEach-Object {
      $Parts = $_ -split '\s+', 2
      if ($Parts.Count -eq 2 -and $Parts[1].TrimStart('*') -eq $Name) { $Parts[0].ToLower() }
    } | Select-Object -First 1
    if (-not $Expected) {
      Stop-Install "The release does not list a checksum for $Name." 'Try again later, or ask the person who sent you this command.'
    }
    $Actual = Get-Sha256 (Join-Path $Folder $Name)
    if ($Actual -ne $Expected) {
      Stop-Install 'The download is damaged (checksum mismatch).' 'Run the command again. If it happens again, ask the person who sent you this command.'
    }
  }

  function Write-Launcher([string]$Path) {
    $Lines = @(
      '@echo off',
      'if /i "%~1"=="--version" (type "%~dp0version.txt" & exit /b 0)',
      'if not defined FREETVBOX_RELEASES if exist "%~dp0releases.txt" set /p FREETVBOX_RELEASES=<"%~dp0releases.txt"',
      'if /i "%~1"=="update" set "PSModulePath="',
      "if /i `"%~1`"==`"update`" powershell -NoProfile -ExecutionPolicy Bypass -File `"%~dp0$ScriptAsset`" update & call exit /b %%errorlevel%%",
      'set "HTTP_PROXY="',
      '"%~dp0freetvbox-installer.exe" %*',
      'exit /b %errorlevel%'
    )
    [IO.File]::WriteAllText($Path, ($Lines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)
  }

  function Open-EnvironmentKey([string]$KeyPath) {
    return [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($KeyPath)
  }

  function Send-EnvironmentChange {
    [Environment]::SetEnvironmentVariable('FreetvboxPathChange', $null, 'User')
  }

  function Test-PathEntry([string]$PathText, [string]$Folder) {
    foreach ($Entry in $PathText -split ';') {
      $Plain = [Environment]::ExpandEnvironmentVariables($Entry.Trim().Trim('"'))
      if ($Plain -and $Plain.TrimEnd('\') -ieq $Folder.TrimEnd('\')) { return $true }
    }
    return $false
  }

  function Add-ToUserPath([string]$Folder, [string]$KeyPath = 'Environment') {
    $Key = Open-EnvironmentKey $KeyPath
    try {
      $Kind = 'ExpandString'
      $Current = ''
      if (@($Key.GetValueNames()) -contains 'Path') {
        $Kind = "$($Key.GetValueKind('Path'))"
        if ($Kind -ne 'ExpandString' -and $Kind -ne 'String') { throw "The user Path has the unexpected type $Kind." }
        $Current = [string]$Key.GetValue('Path', '', 'DoNotExpandEnvironmentNames')
      }
      if (Test-PathEntry $Current $Folder) { return $false }
      $Separator = if ($Current -and -not $Current.EndsWith(';')) { ';' } else { '' }
      $Key.SetValue('Path', "$Current$Separator$Folder", $Kind)
    } finally { $Key.Dispose() }
    Send-EnvironmentChange
    return $true
  }

  function Install-Command([string]$DownloadedProgram, [string]$DownloadedScript) {
    $LauncherPath = Join-Path $ProgramFolder 'freetvbox.cmd'
    $LauncherExisted = Test-Path $LauncherPath
    New-Item -ItemType Directory -Path $ProgramFolder -Force | Out-Null
    $NewProgram = Join-Path $ProgramFolder "$ProgramName.new"
    Copy-Item -Path $DownloadedProgram -Destination $NewProgram -Force
    Move-Item -Path $NewProgram -Destination (Join-Path $ProgramFolder $ProgramName) -Force
    $NewScript = Join-Path $ProgramFolder "$ScriptAsset.new"
    Copy-Item -Path $DownloadedScript -Destination $NewScript -Force
    Move-Item -Path $NewScript -Destination (Join-Path $ProgramFolder $ScriptAsset) -Force
    Set-Content -Path (Join-Path $ProgramFolder 'version.txt') -Value $ReleaseVersion -Encoding ASCII
    $SavedSource = Join-Path $ProgramFolder 'releases.txt'
    if ($env:FREETVBOX_RELEASES) { Set-Content -Path $SavedSource -Value $env:FREETVBOX_RELEASES -Encoding ASCII }
    else { Remove-Item -Path $SavedSource -ErrorAction SilentlyContinue }
    $NewLauncher = "$LauncherPath.new"
    Write-Launcher $NewLauncher
    Move-Item -Path $NewLauncher -Destination $LauncherPath -Force
    $PathChanged = Add-ToUserPath $ProgramFolder
    return (-not $LauncherExisted) -or $PathChanged
  }

  function Test-ProgramStarts([string]$Program) {
    try {
      & $Program --help | Out-Null
      return $LASTEXITCODE -eq 0
    } catch { return $false }
  }

  function Remove-RunFolder([string]$Path) {
    for ($Try = 1; $Try -le 5 -and (Test-Path $Path); $Try++) {
      Remove-Item -Recurse -Force $Path -ErrorAction SilentlyContinue
      if (Test-Path $Path) { Start-Sleep -Seconds 1 }
    }
    if (Test-Path $Path) { Write-Host "Windows still uses this folder. Delete it later: $Path" }
  }

  function Invoke-Uninstall([string]$Program, [string[]]$ProgramArguments) {
    $HomeFolder = Join-Path $HOME ("freetvbox-uninstall-" + [Guid]::NewGuid().ToString('N'))
    $SavedProxy = $env:HTTP_PROXY
    $SavedRunOnce = $env:FREETVBOX_RUN_ONCE
    try {
      if (-not (Test-ProgramStarts $Program)) {
        New-Item -ItemType Directory -Path $HomeFolder | Out-Null
        $Copy = Join-Path $HomeFolder $ProgramName
        Copy-Item -Path $Program -Destination $Copy
        $Program = $Copy
        if (-not (Test-ProgramStarts $Program)) {
          Stop-Install 'Windows did not start the uninstaller. Nothing was changed.' 'Check that antivirus software did not block or remove it, or use another computer.'
        }
      }
      $env:HTTP_PROXY = $null
      $env:FREETVBOX_RUN_ONCE = '1'
      & $Program @ProgramArguments
      if ($LASTEXITCODE -ne 0) { throw "The uninstaller finished with exit code $LASTEXITCODE." }
    } finally {
      $env:HTTP_PROXY = $SavedProxy
      $env:FREETVBOX_RUN_ONCE = $SavedRunOnce
      Remove-RunFolder $HomeFolder
    }
  }

  function Write-CommandNotice {
    Write-Host ''
    Write-Host 'The freetvbox command is now on this computer. Open a new PowerShell window, then run: freetvbox check <box-address>' -ForegroundColor Green
  }

  try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch { }
  [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

  Write-Host ''
  Write-Host "Freetvbox $RunName" -ForegroundColor Cyan
  if ($Removing) { Write-Host 'Removes Freetvbox from the box and starts the Fetch software again.' }
  else { Write-Host 'Turns a Fetch Mighty box into a Freetvbox.' }
  Write-Host ''

  $Asset = Get-Asset
  $ReleaseVersion = Resolve-ReleaseVersion
  $Folder = Join-Path ([IO.Path]::GetTempPath()) ("freetvbox-" + [Guid]::NewGuid().ToString('N'))
  New-Item -ItemType Directory -Path $Folder | Out-Null
  try {
    $Binary = Join-Path $Folder $Asset
    $ScriptCopy = Join-Path $Folder $ScriptAsset
    $Sums = Join-Path $Folder $SumsAsset
    $Signature = Join-Path $Folder $SignatureAsset
    if ($Version) { Write-Host "Downloading the $RunName (version $Version). This can take a minute." }
    else { Write-Host "Downloading the $RunName. This can take a minute." }
    Save-Download (Get-ReleaseUrl $SumsAsset) $Sums
    Save-Download (Get-ReleaseUrl $SignatureAsset) $Signature
    Assert-Signature $Sums $Signature
    $Signed = Get-SignedVersion $Sums
    if ($ReleaseVersion -eq 'unknown') { $ReleaseVersion = $Signed }
    Assert-ReleaseVersion $Signed
    Save-Download (Get-ReleaseUrl $Asset) $Binary
    if ($Removing) {
      Assert-Download $Sums $Folder $Asset
      Write-Host 'Download checked' -ForegroundColor Green
      Invoke-Uninstall $Binary $Arguments
      return
    }
    Save-Download (Get-ReleaseUrl $ScriptAsset) $ScriptCopy
    Assert-Download $Sums $Folder $Asset
    Assert-Download $Sums $Folder $ScriptAsset
    Write-Host 'Download checked' -ForegroundColor Green

    $Announce = try { Install-Command $Binary $ScriptCopy } catch {
      Stop-Install "The freetvbox command could not be saved in $ProgramFolder ($($_.Exception.Message))" 'Close any window that runs freetvbox, check that the disk is not full and that antivirus software did not remove the file, then run the command again.'
    }
    if ($Updating) {
      Write-Host "Freetvbox $ReleaseVersion is installed." -ForegroundColor Green
      if ($Announce) { Write-CommandNotice }
      return
    }

    if ($Arguments.Count -eq 0) { $Arguments = @('install') }
    try { & (Join-Path $ProgramFolder 'freetvbox.cmd') @Arguments } catch {
      Stop-Install "Windows did not start the installer ($($_.Exception.Message))" "Check that antivirus software did not block or remove $ProgramName, then run the command again."
    }
    if ($LASTEXITCODE -ne 0) { Write-Host "The installer finished with exit code $LASTEXITCODE." }
    if ($Announce) { Write-CommandNotice }
  } finally {
    Remove-RunFolder $Folder
  }
}

Install-Freetvbox @args
