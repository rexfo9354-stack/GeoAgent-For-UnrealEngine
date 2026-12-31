using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using UAssetAPI;
using UAssetAPI.ExportTypes;
using UAssetAPI.UnrealTypes;

namespace MegaplantsDiagnostic;

internal static class Program
{
    private static readonly string[] KnownAssetTypeNames =
    [
        "StaticMesh",
        "SkeletalMesh",
        "Skeleton",
        "PhysicsAsset",
        "Material",
        "MaterialInstance",
        "MaterialInstanceConstant",
        "MaterialInstanceDynamic",
        "Texture2D",
        "TextureCube",
        "Blueprint",
        "BlueprintGeneratedClass",
        "AnimBlueprint",
        "AnimSequence",
        "NiagaraSystem",
        "FoliageType_InstancedStaticMesh",
        "FoliageType_Actor",
        "World",
        "DataAsset",
        "PrimaryDataAsset"
    ];

    private static int Main(string[] args)
    {
        var options = CliOptions.Parse(args);
        if (options is null)
        {
            PrintUsage();
            return 2;
        }

        Directory.CreateDirectory(options.OutputDir);

        var files = Directory
            .EnumerateFiles(options.InputDir, "*.uasset", SearchOption.AllDirectories)
            .OrderBy(f => f, StringComparer.OrdinalIgnoreCase)
            .ToList();

        Console.WriteLine($"UAssetAPI: {typeof(UAsset).Assembly.GetName().Version}");
        Console.WriteLine($"Input:  {options.InputDir}");
        Console.WriteLine($"Output: {options.OutputDir}");
        Console.WriteLine($"Found {files.Count} .uasset file(s).");

        var reports = new List<AssetReport>(files.Count);
        foreach (var file in files)
        {
            var report = Diagnose(file, options.InputDir);
            reports.Add(report);
            var status = report.ParseSuccess ? "OK" : "FAIL";
            Console.WriteLine($"[{status}] {report.RelativePath}  type={report.PrimaryAssetType}  eng={report.RecordedEngineVersion ?? "n/a"}");
        }

        WriteReports(options.OutputDir, options.InputDir, reports);
        Console.WriteLine($"Wrote Report.json / Report.csv / Summary.txt under {options.OutputDir}");
        return 0;
    }

    private static void PrintUsage()
    {
        Console.WriteLine("MegaplantsDiagnostic — read-only .uasset package diagnostics (Task 02)");
        Console.WriteLine();
        Console.WriteLine("Usage:");
        Console.WriteLine("  MegaplantsDiagnostic --input <dir> --output <dir>");
        Console.WriteLine();
        Console.WriteLine("Does not modify source assets. Uses UAssetAPI 1.1.0.");
    }

    private static AssetReport Diagnose(string filePath, string inputRoot)
    {
        var info = new FileInfo(filePath);
        var shaBefore = ComputeSha256(filePath);
        var relative = Path.GetRelativePath(inputRoot, filePath);

        var report = new AssetReport
        {
            FileName = info.Name,
            RelativePath = relative.Replace('\\', '/'),
            FullPath = filePath,
            FileSize = info.Length,
            Sha256 = shaBefore,
            ParseSuccess = false
        };

        UAsset? asset = null;
        string? parseError = null;
        var usedSkipExports = false;

        try
        {
            asset = new UAsset(filePath, EngineVersion.UNKNOWN);
        }
        catch (Exception ex)
        {
            parseError = ex.GetType().Name + ": " + ex.Message;
            try
            {
                asset = new UAsset(
                    filePath,
                    EngineVersion.UNKNOWN,
                    mappings: null,
                    CustomSerializationFlags.SkipLoadingExports);
                usedSkipExports = true;
                parseError = "Export/full parse failed; header+imports loaded with SkipLoadingExports. Original: " + parseError;
            }
            catch (Exception ex2)
            {
                report.ParseError = parseError + " | Retry(SkipLoadingExports) " + ex2.GetType().Name + ": " + ex2.Message;
                VerifyShaUnchanged(filePath, shaBefore, report);
                return report;
            }
        }

        try
        {
            FillFromAsset(report, asset!, usedSkipExports, parseError);
        }
        catch (Exception ex)
        {
            report.ParseSuccess = false;
            report.ParseError = (parseError is null ? "" : parseError + " | ") +
                                "Post-parse analysis failed: " + ex.GetType().Name + ": " + ex.Message;
        }

        VerifyShaUnchanged(filePath, shaBefore, report);
        return report;
    }

    private static void FillFromAsset(AssetReport report, UAsset asset, bool usedSkipExports, string? partialError)
    {
        report.PackageName = asset.FolderName?.ToString();
        report.ObjectVersion = asset.ObjectVersion.ToString();
        report.ObjectVersionUE5 = asset.ObjectVersionUE5.ToString();
        report.LegacyFileVersion = asset.LegacyFileVersion;
        report.IsUnversioned = asset.IsUnversioned;
        report.UseSeparateBulkDataFiles = asset.UseSeparateBulkDataFiles;
        report.EstimatedEngineVersion = SafeGetEngineVersion(asset);
        report.RecordedEngineVersion = FormatEngineVersion(asset.RecordedEngineVersion);
        report.RecordedCompatibleWithEngineVersion = FormatEngineVersion(asset.RecordedCompatibleWithEngineVersion);
        report.ExportCount = asset.Exports?.Count ?? 0;
        report.ImportCount = asset.Imports?.Count ?? 0;
        report.UsedSkipLoadingExports = usedSkipExports;

        var exportTypes = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        string? preferredByName = null;
        var fileStem = Path.GetFileNameWithoutExtension(report.FileName);
        if (asset.Exports is not null)
        {
            foreach (var export in asset.Exports)
            {
                var typeName = ResolveExportClassName(asset, export) ?? "Unknown";
                exportTypes[typeName] = exportTypes.TryGetValue(typeName, out var c) ? c + 1 : 1;

                var objectName = export.ObjectName?.ToString();
                if (preferredByName is null
                    && !string.IsNullOrWhiteSpace(objectName)
                    && string.Equals(objectName, fileStem, StringComparison.OrdinalIgnoreCase)
                    && !IsSidecarExportClass(typeName))
                {
                    preferredByName = typeName;
                }
            }
        }

        report.ExportTypes = exportTypes
            .OrderByDescending(kv => PrimaryTypeRank(ClassifyAssetType(kv.Key)))
            .ThenByDescending(kv => kv.Value)
            .ThenBy(kv => kv.Key, StringComparer.OrdinalIgnoreCase)
            .Select(kv => new ExportTypeCount { Type = ClassifyAssetType(kv.Key), RawClassName = kv.Key, Count = kv.Value })
            .ToList();

        if (!string.IsNullOrWhiteSpace(preferredByName))
            report.PrimaryAssetType = ClassifyAssetType(preferredByName);
        else if (report.ExportTypes.Count == 0)
            report.PrimaryAssetType = "Unknown";
        else
            report.PrimaryAssetType = report.ExportTypes[0].Type;

        var externalPackages = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
        CollectImportPackages(asset, externalPackages);
        if (asset.SoftPackageReferenceList is not null)
        {
            foreach (var soft in asset.SoftPackageReferenceList)
            {
                var s = soft?.ToString();
                if (!string.IsNullOrWhiteSpace(s))
                    externalPackages.Add(NormalizePackagePath(s));
            }
        }

        if (asset.SoftObjectPathList is not null)
        {
            foreach (var soft in asset.SoftObjectPathList)
            {
                var assetPath = soft.AssetPath.PackageName?.ToString();
                if (!string.IsNullOrWhiteSpace(assetPath))
                    externalPackages.Add(NormalizePackagePath(assetPath));
            }
        }

        // Exclude self package if present.
        if (!string.IsNullOrWhiteSpace(report.PackageName))
            externalPackages.Remove(NormalizePackagePath(report.PackageName));

        report.ExternalPackageReferences = externalPackages.ToList();

        var missing = new List<string>();
        foreach (var pkg in externalPackages)
        {
            if (IsEngineOrScriptPackage(pkg))
                continue;
            if (!PackageLikelyPresentOnDisk(pkg, report.FullPath))
                missing.Add(pkg);
        }

        report.MissingExternalPackageReferences = missing;
        report.HasUnresolvedSerializationHints = usedSkipExports
            || (asset.OtherAssetsFailedToAccess is { Count: > 0 });

        if (usedSkipExports)
        {
            report.ParseSuccess = false;
            report.ParseError = partialError ?? "Parsed with SkipLoadingExports; export bodies not fully deserialized.";
        }
        else
        {
            report.ParseSuccess = true;
            report.ParseError = partialError;
        }
    }

    private static string? SafeGetEngineVersion(UAsset asset)
    {
        try
        {
            return asset.GetEngineVersion().ToString();
        }
        catch
        {
            return null;
        }
    }

    private static string? FormatEngineVersion(FEngineVersion version)
    {
        // Default/zero versions are not meaningful.
        if (version.Major == 0 && version.Minor == 0 && version.Patch == 0 && version.Changelist == 0)
            return null;

        var branch = version.Branch?.ToString();
        var core = $"{version.Major}.{version.Minor}.{version.Patch}";
        if (version.Changelist != 0)
            core += $"+{version.Changelist}";
        if (!string.IsNullOrWhiteSpace(branch))
            core += $" ({branch})";
        return core;
    }

    private static string? ResolveExportClassName(UAsset asset, Export export)
    {
        try
        {
            if (export.ClassIndex is null || export.ClassIndex.IsNull())
                return null;

            if (export.ClassIndex.IsImport())
            {
                var imp = export.ClassIndex.ToImport(asset);
                return imp?.ObjectName?.ToString() ?? imp?.ClassName?.ToString();
            }

            if (export.ClassIndex.IsExport())
            {
                var cls = export.ClassIndex.ToExport(asset);
                return cls?.ObjectName?.ToString();
            }
        }
        catch
        {
            // Ignore resolution failures; classify as Unknown.
        }

        return null;
    }

    private static string ClassifyAssetType(string rawClassName)
    {
        if (string.IsNullOrWhiteSpace(rawClassName) || rawClassName.Equals("Unknown", StringComparison.OrdinalIgnoreCase))
            return "Unknown";

        if (rawClassName.Contains("MaterialInstance", StringComparison.OrdinalIgnoreCase))
            return "MaterialInstance";
        if (rawClassName.Equals("Material", StringComparison.OrdinalIgnoreCase))
            return "Material";
        if (rawClassName.Contains("StaticMesh", StringComparison.OrdinalIgnoreCase))
            return "StaticMesh";
        if (rawClassName.Contains("SkeletalMesh", StringComparison.OrdinalIgnoreCase))
            return "SkeletalMesh";
        if (rawClassName.Contains("Texture2D", StringComparison.OrdinalIgnoreCase))
            return "Texture2D";
        if (rawClassName.Contains("Blueprint", StringComparison.OrdinalIgnoreCase))
            return "Blueprint";

        foreach (var known in KnownAssetTypeNames)
        {
            if (rawClassName.Equals(known, StringComparison.OrdinalIgnoreCase))
                return known;
        }

        return "Other:" + rawClassName;
    }

    private static bool IsSidecarExportClass(string rawClassName)
    {
        return rawClassName.Contains("AssetImportData", StringComparison.OrdinalIgnoreCase)
               || rawClassName.Contains("AnimCurveMetaData", StringComparison.OrdinalIgnoreCase)
               || rawClassName.Equals("MetaData", StringComparison.OrdinalIgnoreCase)
               || rawClassName.Equals("ObjectRedirector", StringComparison.OrdinalIgnoreCase)
               || rawClassName.Equals("Package", StringComparison.OrdinalIgnoreCase);
    }

    private static int PrimaryTypeRank(string classified)
    {
        return classified switch
        {
            "StaticMesh" => 100,
            "SkeletalMesh" => 95,
            "Skeleton" => 90,
            "Texture2D" => 85,
            "MaterialInstance" => 80,
            "Material" => 75,
            "Blueprint" => 70,
            "PhysicsAsset" => 65,
            "World" => 60,
            "Unknown" => 0,
            _ when classified.StartsWith("Other:", StringComparison.Ordinal) => 10,
            _ => 40
        };
    }

    private static void CollectImportPackages(UAsset asset, SortedSet<string> packages)
    {
        if (asset.Imports is null || asset.Imports.Count == 0)
            return;

        for (var i = 0; i < asset.Imports.Count; i++)
        {
            var import = asset.Imports[i];
            var package = ResolveImportPackageName(asset, import);
            if (!string.IsNullOrWhiteSpace(package))
                packages.Add(NormalizePackagePath(package));
        }
    }

    private static string? ResolveImportPackageName(UAsset asset, Import import)
    {
        if (import.PackageName is not null)
        {
            var direct = import.PackageName.ToString();
            if (!string.IsNullOrWhiteSpace(direct) && !direct.Equals("None", StringComparison.OrdinalIgnoreCase))
                return direct;
        }

        // Walk outer chain; top-level package imports have ClassName == "Package".
        var current = import;
        var guard = 0;
        while (guard++ < 64)
        {
            if (current.ClassName is not null &&
                current.ClassName.ToString().Equals("Package", StringComparison.OrdinalIgnoreCase))
            {
                return current.ObjectName?.ToString();
            }

            if (current.OuterIndex is null || current.OuterIndex.IsNull() || !current.OuterIndex.IsImport())
                break;

            try
            {
                current = current.OuterIndex.ToImport(asset);
            }
            catch
            {
                break;
            }

            if (current is null)
                break;
        }

        return null;
    }

    private static string NormalizePackagePath(string packagePath)
    {
        var p = packagePath.Trim().Replace('\\', '/');
        if (p.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase))
            p = p[..^7];
        return p;
    }

    private static bool IsEngineOrScriptPackage(string packagePath)
    {
        return packagePath.StartsWith("/Engine/", StringComparison.OrdinalIgnoreCase)
               || packagePath.StartsWith("/Script/", StringComparison.OrdinalIgnoreCase)
               || packagePath.StartsWith("/Editor/", StringComparison.OrdinalIgnoreCase);
    }

    private static bool PackageLikelyPresentOnDisk(string packagePath, string currentAssetPath)
    {
        // /Game/... maps under nearest Content folder.
        var contentRoot = FindContentRoot(currentAssetPath);
        if (contentRoot is null)
            return false;

        string relative;
        if (packagePath.StartsWith("/Game/", StringComparison.OrdinalIgnoreCase))
            relative = packagePath["/Game/".Length..];
        else if (packagePath.StartsWith("/"))
        {
            // Plugin/content mounts: /PluginName/... → try Content/<tail> and sibling plugin Content.
            var trimmed = packagePath.TrimStart('/');
            var slash = trimmed.IndexOf('/');
            relative = slash >= 0 ? trimmed[(slash + 1)..] : trimmed;
        }
        else
        {
            relative = packagePath;
        }

        var candidate = Path.Combine(contentRoot, relative.Replace('/', Path.DirectorySeparatorChar) + ".uasset");
        if (File.Exists(candidate))
            return true;

        // Also search under the scanned tree next to the current asset (one level up repeatedly).
        var dir = Path.GetDirectoryName(currentAssetPath);
        for (var i = 0; i < 8 && dir is not null; i++)
        {
            var alt = Path.Combine(dir, Path.GetFileName(relative) + ".uasset");
            if (File.Exists(alt))
                return true;
            dir = Path.GetDirectoryName(dir);
        }

        return false;
    }

    private static string? FindContentRoot(string assetPath)
    {
        var dir = Path.GetDirectoryName(assetPath);
        while (!string.IsNullOrEmpty(dir))
        {
            if (string.Equals(Path.GetFileName(dir), "Content", StringComparison.OrdinalIgnoreCase))
                return dir;
            dir = Path.GetDirectoryName(dir);
        }

        return Path.GetDirectoryName(assetPath);
    }

    private static string ComputeSha256(string path)
    {
        using var stream = File.OpenRead(path);
        var hash = SHA256.HashData(stream);
        return Convert.ToHexString(hash).ToLowerInvariant();
    }

    private static void VerifyShaUnchanged(string path, string shaBefore, AssetReport report)
    {
        var shaAfter = ComputeSha256(path);
        report.Sha256After = shaAfter;
        report.Sha256Unchanged = string.Equals(shaBefore, shaAfter, StringComparison.OrdinalIgnoreCase);
        if (!report.Sha256Unchanged)
        {
            report.ParseSuccess = false;
            report.ParseError = (report.ParseError is null ? "" : report.ParseError + " | ") +
                                "CRITICAL: source SHA256 changed during diagnosis (tool must be read-only).";
        }
    }

    private static void WriteReports(string outputDir, string inputDir, List<AssetReport> reports)
    {
        var jsonOptions = new JsonSerializerOptions
        {
            WriteIndented = true,
            DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
        };

        var payload = new
        {
            Tool = "MegaplantsDiagnostic",
            UAssetAPIVersion = typeof(UAsset).Assembly.GetName().Version?.ToString(),
            GeneratedAtUtc = DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture),
            InputDirectory = inputDir,
            FileCount = reports.Count,
            ParseSuccessCount = reports.Count(r => r.ParseSuccess),
            ParseFailureCount = reports.Count(r => !r.ParseSuccess),
            ShaIntegrityOk = reports.All(r => r.Sha256Unchanged),
            Assets = reports
        };

        File.WriteAllText(Path.Combine(outputDir, "Report.json"), JsonSerializer.Serialize(payload, jsonOptions), Encoding.UTF8);

        var csv = new StringBuilder();
        csv.AppendLine("FileName,RelativePath,FileSize,SHA256,PackageName,RecordedEngineVersion,ObjectVersion,ObjectVersionUE5,ExportCount,ImportCount,PrimaryAssetType,ExternalPackageReferences,MissingExternalPackageReferences,ParseSuccess,ParseError,Sha256Unchanged");
        foreach (var r in reports)
        {
            csv.Append(Csv(r.FileName)).Append(',')
                .Append(Csv(r.RelativePath)).Append(',')
                .Append(r.FileSize.ToString(CultureInfo.InvariantCulture)).Append(',')
                .Append(Csv(r.Sha256)).Append(',')
                .Append(Csv(r.PackageName)).Append(',')
                .Append(Csv(r.RecordedEngineVersion)).Append(',')
                .Append(Csv(r.ObjectVersion)).Append(',')
                .Append(Csv(r.ObjectVersionUE5)).Append(',')
                .Append(r.ExportCount.ToString(CultureInfo.InvariantCulture)).Append(',')
                .Append(r.ImportCount.ToString(CultureInfo.InvariantCulture)).Append(',')
                .Append(Csv(r.PrimaryAssetType)).Append(',')
                .Append(Csv(string.Join('|', r.ExternalPackageReferences))).Append(',')
                .Append(Csv(string.Join('|', r.MissingExternalPackageReferences))).Append(',')
                .Append(r.ParseSuccess ? "true" : "false").Append(',')
                .Append(Csv(r.ParseError)).Append(',')
                .Append(r.Sha256Unchanged ? "true" : "false")
                .AppendLine();
        }

        File.WriteAllText(Path.Combine(outputDir, "Report.csv"), csv.ToString(), Encoding.UTF8);

        var summary = new StringBuilder();
        summary.AppendLine("MegaplantsDiagnostic Summary (Task 02)");
        summary.AppendLine("=====================================");
        summary.AppendLine($"GeneratedAtUtc: {payload.GeneratedAtUtc}");
        summary.AppendLine($"UAssetAPI: {payload.UAssetAPIVersion}");
        summary.AppendLine($"Input: {inputDir}");
        summary.AppendLine($"Files: {reports.Count}");
        summary.AppendLine($"ParseSuccess: {payload.ParseSuccessCount}");
        summary.AppendLine($"ParseFailure: {payload.ParseFailureCount}");
        summary.AppendLine($"SHA256 integrity (unchanged): {payload.ShaIntegrityOk}");
        summary.AppendLine();
        summary.AppendLine("Engine versions observed:");
        foreach (var group in reports.GroupBy(r => r.RecordedEngineVersion ?? "(unreadable)").OrderBy(g => g.Key))
            summary.AppendLine($"  {group.Key}: {group.Count()}");
        summary.AppendLine();
        summary.AppendLine("Primary asset types:");
        foreach (var group in reports.GroupBy(r => r.PrimaryAssetType).OrderByDescending(g => g.Count()))
            summary.AppendLine($"  {group.Key}: {group.Count()}");
        summary.AppendLine();
        summary.AppendLine("External package references (unique, non-engine):");
        var allExt = reports.SelectMany(r => r.ExternalPackageReferences)
            .Where(p => !IsEngineOrScriptPackage(p))
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .OrderBy(p => p, StringComparer.OrdinalIgnoreCase)
            .ToList();
        summary.AppendLine($"  Count: {allExt.Count}");
        foreach (var p in allExt.Take(200))
            summary.AppendLine($"  - {p}");
        if (allExt.Count > 200)
            summary.AppendLine($"  ... and {allExt.Count - 200} more");
        summary.AppendLine();
        summary.AppendLine("Missing external package references (heuristic disk check):");
        var allMissing = reports.SelectMany(r => r.MissingExternalPackageReferences)
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .OrderBy(p => p, StringComparer.OrdinalIgnoreCase)
            .ToList();
        summary.AppendLine($"  Count: {allMissing.Count}");
        foreach (var p in allMissing.Take(200))
            summary.AppendLine($"  - {p}");
        summary.AppendLine();
        summary.AppendLine("Failures:");
        var failures = reports.Where(r => !r.ParseSuccess).ToList();
        if (failures.Count == 0)
            summary.AppendLine("  (none)");
        else
        {
            foreach (var f in failures)
                summary.AppendLine($"  - {f.RelativePath}: {f.ParseError}");
        }

        summary.AppendLine();
        summary.AppendLine("Notes:");
        summary.AppendLine("- Read-only: original files were not modified.");
        summary.AppendLine("- ParseSuccess does NOT mean UE5.3.2 can load the asset.");
        summary.AppendLine("- Absence of .uexp/.ubulk alone is not treated as corruption.");

        File.WriteAllText(Path.Combine(outputDir, "Summary.txt"), summary.ToString(), Encoding.UTF8);
    }

    private static string Csv(string? value)
    {
        value ??= "";
        if (value.Contains('"') || value.Contains(',') || value.Contains('\n') || value.Contains('\r'))
            return "\"" + value.Replace("\"", "\"\"") + "\"";
        return value;
    }
}

internal sealed class CliOptions
{
    public required string InputDir { get; init; }
    public required string OutputDir { get; init; }

    public static CliOptions? Parse(string[] args)
    {
        string? input = null;
        string? output = null;
        for (var i = 0; i < args.Length; i++)
        {
            var a = args[i];
            if ((a is "--input" or "-i") && i + 1 < args.Length)
                input = args[++i];
            else if ((a is "--output" or "-o") && i + 1 < args.Length)
                output = args[++i];
            else if (a is "--help" or "-h")
                return null;
        }

        if (string.IsNullOrWhiteSpace(input) || string.IsNullOrWhiteSpace(output))
            return null;
        if (!Directory.Exists(input))
        {
            Console.Error.WriteLine("Input directory does not exist: " + input);
            return null;
        }

        return new CliOptions
        {
            InputDir = Path.GetFullPath(input),
            OutputDir = Path.GetFullPath(output)
        };
    }
}

internal sealed class AssetReport
{
    public string FileName { get; set; } = "";
    public string RelativePath { get; set; } = "";
    public string FullPath { get; set; } = "";
    public long FileSize { get; set; }
    public string Sha256 { get; set; } = "";
    public string? Sha256After { get; set; }
    public bool Sha256Unchanged { get; set; }
    public string? PackageName { get; set; }
    public string? RecordedEngineVersion { get; set; }
    public string? RecordedCompatibleWithEngineVersion { get; set; }
    public string? EstimatedEngineVersion { get; set; }
    public string? ObjectVersion { get; set; }
    public string? ObjectVersionUE5 { get; set; }
    public int? LegacyFileVersion { get; set; }
    public bool? IsUnversioned { get; set; }
    public bool? UseSeparateBulkDataFiles { get; set; }
    public int ExportCount { get; set; }
    public int ImportCount { get; set; }
    public string PrimaryAssetType { get; set; } = "Unknown";
    public List<ExportTypeCount> ExportTypes { get; set; } = [];
    public List<string> ExternalPackageReferences { get; set; } = [];
    public List<string> MissingExternalPackageReferences { get; set; } = [];
    public bool HasUnresolvedSerializationHints { get; set; }
    public bool UsedSkipLoadingExports { get; set; }
    public bool ParseSuccess { get; set; }
    public string? ParseError { get; set; }
}

internal sealed class ExportTypeCount
{
    public string Type { get; set; } = "Unknown";
    public string RawClassName { get; set; } = "";
    public int Count { get; set; }
}
