# Read-only environment report. No downloads, elevation, or third-party programs.
$ErrorActionPreference = "Stop"

if ($env:OS -ne "Windows_NT") {
    throw "This report requires Windows."
}

$os = Get-CimInstance Win32_OperatingSystem
Write-Output "Windows version: $($os.Version), build: $($os.BuildNumber), architecture: $($os.OSArchitecture)"
Write-Output "PowerShell version: $($PSVersionTable.PSVersion)"

try {
    $adapters = @(Get-CimInstance Win32_VideoController)
    foreach ($adapter in $adapters) {
        Write-Output "Display adapter: $($adapter.Name)"
        Write-Output "  Driver: $($adapter.DriverVersion)"
        Write-Output "  Current mode: $($adapter.CurrentHorizontalResolution)x$($adapter.CurrentVerticalResolution) at $($adapter.CurrentRefreshRate) Hz"
    }
} catch {
    Write-Output "Display adapter information unavailable: $($_.Exception.Message)"
}

foreach ($name in @("cl.exe", "cmake.exe", "nvcc.exe", "python.exe")) {
    $available = [bool](Get-Command $name -ErrorAction SilentlyContinue)
    Write-Output "Available on current PATH: $name = $available"
}

try {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime -ErrorAction Stop
    $capture = [Windows.Graphics.Capture.GraphicsCaptureSession, Windows.Graphics.Capture, ContentType = WindowsRuntime]
    Write-Output "Windows Graphics Capture IsSupported: $($capture::IsSupported())"
} catch {
    Write-Output "Windows Graphics Capture support query unavailable in this PowerShell session."
}

Write-Output "Notes: PATH checks apply only to this shell. The capture query does not test a particular window or GPU."
