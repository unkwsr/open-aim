// Headless VALORANT extractor for skin imports (reads the paks, never writes them).
//
// Usage:
//   --dry-run                                  resolve the game directory, UE version, AES key and
//                                              .usmap, then print which source each came from
//   list <regex>                               <regex> may be @file to read it from a file
//   json <regex> <outdir>
//   export <regex> <outdir> [actorx|gltf|ue]   textures to png, meshes to psk, glb or uemodel,
//                                              animations to psa (actorx) or ueanim
//   sounds <regex> <outdir>                    Wwise events to wem or ogg files
//   index <outdir> [skin-regex]                asset index NDJSON for tools/asset_index (AssetIndex.cs)
//
// Inputs are resolved without FModel when possible:
//   game directory  AIMVAL_VALORANT_DIR, FModel's AppSettings.json, Riot Client install records
//   UE version      FModel's AppSettings.json, else the GAME_Valorant value FModel writes
//   AES key         AIMVAL_AES_KEY, uedb.dev, the last-good cache, FModel's AppSettings.json
//   .usmap          AIMVAL_USMAP, uedb.dev (cached by version), FModel's mappings folder
//
// The AES key is never printed. Network requests time out after 15 seconds.
// Derived from the PreludeChaos-Work headless extractor.
using System.Diagnostics;
using System.Text.Json;
using System.Text.RegularExpressions;
using CUE4Parse.Compression;
using CUE4Parse.Encryption.Aes;
using CUE4Parse.FileProvider;
using CUE4Parse.MappingsProvider.Usmap;
using CUE4Parse.UE4.Assets.Exports.Wwise;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Versions;
using CUE4Parse.UE4.Wwise;
using CUE4Parse_Conversion;
using CUE4Parse_Conversion.Options;

const string AesEndpoint = "https://uedb.dev/svc/api/v1/valorant/aes";
const string MappingsEndpoint = "https://uedb.dev/svc/api/v1/valorant/mappings";
const int RequestTimeoutSeconds = 15;

if (args.Length == 0)
{
    Usage();
    return 2;
}

var nextGameCheck = 0L;
bool GameStopped(bool force = false)
{
    var now = Environment.TickCount64;
    if (!force && now < nextGameCheck) return true;
    nextGameCheck = now + 250;
    var processes = Process.GetProcessesByName("VALORANT-Win64-Shipping");
    foreach (var process in processes) process.Dispose();
    if (processes.Length == 0) return true;
    Console.Error.WriteLine("Extraction stopped because VALORANT is running.");
    return false;
}

if (args[0] == "--dry-run")
{
    if (args.Length != 1)
    {
        Usage();
        return 2;
    }
    if (!GameStopped(force: true)) return 3;
    var dry = await TryResolve();
    if (dry == null) return 1;
    Console.WriteLine($"AES key: {Describe(dry.KeySource, dry.KeyVersion)}");
    Console.WriteLine($"Mappings: {Describe(dry.UsmapSource, dry.UsmapVersion)}");
    Console.WriteLine($"Game directory: {dry.GameDirectorySource} ({dry.GameDirectory})");
    Console.WriteLine($"UE version: {dry.GameSource} ({(int)dry.Game})");
    Console.WriteLine($"Cache: {dry.CacheDirectory}");
    return 0;
}

if (args.Length < 2)
{
    Usage();
    return 2;
}

if (!GameStopped(force: true)) return 3;

var inputs = await TryResolve();
if (inputs == null) return 1;
Console.Error.WriteLine($"AES key: {Describe(inputs.KeySource, inputs.KeyVersion)}");
Console.Error.WriteLine($"Mappings: {Describe(inputs.UsmapSource, inputs.UsmapVersion)}");
Console.Error.WriteLine($"Game directory: {inputs.GameDirectorySource} ({inputs.GameDirectory})");
Console.Error.WriteLine($"UE version: {inputs.GameSource} ({(int)inputs.Game})");

var gameDir = inputs.GameDirectory;
var game = inputs.Game;
var key = inputs.Key;
var usmap = inputs.Usmap;

await ZlibHelper.InitializeAsync();
await OodleHelper.InitializeAsync(Path.Combine(AppContext.BaseDirectory, OodleHelper.OodleFileName));
using var provider = new DefaultFileProvider(gameDir, SearchOption.TopDirectoryOnly,
    new VersionContainer(game), StringComparer.OrdinalIgnoreCase);
provider.MappingsContainer = new FileUsmapTypeMappingsProvider(usmap);
// Supply the reader for both the initial archive and IoStore partitions CUE4Parse opens later.
// CUE4Parse's FRandomAccessFileStreamArchive.Clone reopens with the same sharing flags.
FRandomAccessFileStreamArchive OpenArchive(string path) => new(path,
    File.OpenHandle(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete,
        FileOptions.Asynchronous), provider.Versions);
foreach (var archive in Directory.EnumerateFiles(gameDir))
{
    if (!GameStopped()) return 3;
    if (Path.GetExtension(archive).ToUpperInvariant() is ".PAK" or ".UTOC")
    {
        provider.RegisterVfs([OpenArchive(archive)], OpenArchive);
    }
}
if (!GameStopped(force: true)) return 3;
await provider.SubmitKeyAsync(new FGuid(), new FAesKey(key));
if (!GameStopped(force: true)) return 3;
provider.PostMount();
Console.WriteLine($"Mounted {provider.Files.Count} files");

if (args[0] == "index")
{
    return await AssetIndex.RunAsync(provider, args[1], args.Length > 2 ? args[2] : null,
        inputs.KeyVersion ?? "unknown", force => GameStopped(force));
}

// "@path" reads the regex from a file, for patterns longer than the Windows command line.
var patternText = args[1].StartsWith('@') ? File.ReadAllText(args[1][1..]).Trim() : args[1];
var pattern = new Regex(patternText, RegexOptions.IgnoreCase);
var hits = provider.Files
    .Where(entry => entry.Value.IsUePackage && pattern.IsMatch(entry.Key))
    .Select(entry => entry.Value)
    .OrderBy(file => file.Path, StringComparer.Ordinal)
    .ToList();
Console.WriteLine($"Packages: {hits.Count}");
if (args[0] == "list")
{
    foreach (var file in hits)
    {
        if (!GameStopped()) return 3;
        Console.WriteLine(file.Path);
    }
    return GameStopped(force: true) ? 0 : 3;
}

var outDir = args[2];
Directory.CreateDirectory(outDir);

if (args[0] == "json")
{
    foreach (var file in hits)
    {
        if (!GameStopped()) return 3;
        try
        {
            var package = await provider.LoadPackageAsync(file.Path);
            var target = Path.Combine(outDir, Path.ChangeExtension(file.Path, ".json"));
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.WriteAllText(target, Newtonsoft.Json.JsonConvert.SerializeObject(
                package.GetExports(), Newtonsoft.Json.Formatting.Indented));
        }
        catch (Exception error)
        {
            Console.WriteLine($"FAIL {file.Path}: {error.Message}");
        }
    }
    return GameStopped(force: true) ? 0 : 3;
}

if (args[0] == "sounds")
{
    var wwise = new WwiseProvider(provider, gameDir);
    var written = 0;
    foreach (var file in hits)
    {
        if (!GameStopped()) return 3;
        try
        {
            var package = await provider.LoadPackageAsync(file.Path);
            foreach (var export in package.GetExports().OfType<UAkAudioEvent>())
            {
                foreach (var sound in wwise.ExtractAudioEventSounds(export))
                {
                    var target = Path.Combine(outDir, sound.OutputPath.Replace('/', Path.DirectorySeparatorChar)
                        + "." + sound.Extension.ToLowerInvariant());
                    Directory.CreateDirectory(Path.GetDirectoryName(target)!);
                    File.WriteAllBytes(target, sound.GetData());
                    Console.WriteLine($"  {target}");
                    written++;
                }
            }
        }
        catch (Exception error)
        {
            Console.WriteLine($"FAIL {file.Path}: {error.Message}");
        }
    }
    Console.WriteLine($"Wrote {written} sounds");
    return GameStopped(force: true) ? 0 : 3;
}

var format = (args.Length > 3 ? args[3] : "actorx").ToLowerInvariant() switch
{
    "gltf" => EMeshFormat.Gltf2,
    "ue" => EMeshFormat.UEFormat,
    _ => EMeshFormat.ActorX,
};
int ok = 0, fail = 0;
foreach (var file in hits)
{
    if (!GameStopped()) return 3;
    try
    {
        var package = await provider.LoadPackageAsync(file.Path);
        var session = new ExportSession { MaxDegreeOfParallelism = 4 };
        // ExportSession.Add throws on UBodySetup and similar, so wrap each export.
        foreach (var export in package.GetExports())
        {
            try
            {
                session.Add(export);
            }
            catch (Exception)
            {
                // Unsupported export type, ignore it.
            }
        }
        var results = await session.RunAsync(outDir, new ExportOptions(meshFormat: format));
        var failed = results.Where(result => !result.Success).ToArray();
        foreach (var result in failed)
        {
            Console.WriteLine($"FAIL {result.ObjectPath}: {result.Error?.Message ?? "no output"}");
        }
        if (failed.Length > 0)
        {
            fail++;
            continue;
        }
        ok++;
    }
    catch (Exception error)
    {
        Console.WriteLine($"FAIL {file.Path}: {error.Message}");
        fail++;
    }
}
Console.WriteLine($"Exported {ok}, failed {fail}");
return GameStopped(force: true) ? 0 : 3;

static void Usage()
{
    Console.Error.WriteLine("--dry-run | list <regex> | json <regex> <outdir> | export <regex> <outdir> [actorx|gltf|ue]"
        + " | sounds <regex> <outdir> | index <outdir> [skin-regex]");
}

async Task<Inputs.ResolvedInputs?> TryResolve()
{
    try
    {
        return await Inputs.ResolveAsync(AesEndpoint, MappingsEndpoint, RequestTimeoutSeconds);
    }
    catch (InvalidOperationException error)
    {
        Console.Error.WriteLine(error.Message);
        return null;
    }
}

static string Describe(string source, string? version)
{
    return version is null ? source : $"{source} (version {version})";
}

internal static class Inputs
{
    // FModel stores 84082691 for VALORANT on 2026-12-04. GAME_Valorant is GAME_UE5_3 + 3.
    private const EGame DefaultGame = (EGame)84082691;

    public static async Task<ResolvedInputs> ResolveAsync(string aesEndpoint, string mappingsEndpoint,
        int timeoutSeconds)
    {
        var cacheDirectory = Path.Combine(LocalDataDirectory(), "valorant-cache");
        using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(timeoutSeconds) };
        http.DefaultRequestHeaders.TryAddWithoutValidation("User-Agent", "AimVal-Extract/1.0");
        var fmodel = FModelSettings.Find();
        var (gameDirectory, gameDirectorySource) = ResolveGameDirectory(fmodel);
        var (game, gameSource) = ResolveGame(fmodel);
        var key = await ResolveKeyAsync(http, aesEndpoint, cacheDirectory, fmodel, timeoutSeconds);
        var usmap = await ResolveUsmapAsync(http, mappingsEndpoint, cacheDirectory, fmodel, timeoutSeconds);
        return new ResolvedInputs(gameDirectory, gameDirectorySource, game, gameSource,
            key.Value, key.Source, key.Version, usmap.Path, usmap.Source, usmap.Version, cacheDirectory);
    }

    // The importer resolves the same local layer: AIMVAL_ASSETS, else the repo's assets-local.
    private static string LocalDataDirectory()
    {
        var assets = Environment.GetEnvironmentVariable("AIMVAL_ASSETS");
        if (!string.IsNullOrWhiteSpace(assets))
        {
            return FullPath(assets, "AIMVAL_ASSETS");
        }
        var repo = FindRepoRoot();
        if (repo != null)
        {
            return Path.Combine(repo, "assets-local");
        }
        var packs = Environment.GetEnvironmentVariable("AIMVAL_PACK_ROOT");
        if (!string.IsNullOrWhiteSpace(packs))
        {
            return FullPath(packs, "AIMVAL_PACK_ROOT");
        }
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "AimVal", "assets-local");
    }

    private static string? FindRepoRoot()
    {
        foreach (var start in new[] { Directory.GetCurrentDirectory(), AppContext.BaseDirectory })
        {
            for (var directory = new DirectoryInfo(start); directory != null; directory = directory.Parent)
            {
                if (File.Exists(Path.Combine(directory.FullName, "data", "maps.json")))
                {
                    return directory.FullName;
                }
            }
        }
        return null;
    }

    private static (string Path, string Source) ResolveGameDirectory(FModelSettings? fmodel)
    {
        var configured = Environment.GetEnvironmentVariable("AIMVAL_VALORANT_DIR");
        if (!string.IsNullOrWhiteSpace(configured))
        {
            var paks = ToPaksDirectory(configured);
            if (!Directory.Exists(paks))
            {
                throw new InvalidOperationException(
                    $"AIMVAL_VALORANT_DIR is {configured}, but no paks folder exists at {paks}. "
                    + "Point it at the VALORANT install folder or its ShooterGame/Content/Paks folder.");
            }
            return (paks, "AIMVAL_VALORANT_DIR");
        }

        if (fmodel?.GameDirectory is { Length: > 0 } configuredByFModel
            && LooksLikeValorant(configuredByFModel) && Directory.Exists(configuredByFModel))
        {
            return (configuredByFModel, "FModel AppSettings.json");
        }

        foreach (var (install, source) in RiotInstalls())
        {
            var paks = ToPaksDirectory(install);
            if (Directory.Exists(paks))
            {
                return (paks, source);
            }
        }

        throw new InvalidOperationException(
            "Could not find the VALORANT install. Set AIMVAL_VALORANT_DIR to the VALORANT install folder "
            + "or its ShooterGame/Content/Paks folder, or open the Riot Client once so it writes "
            + "C:\\ProgramData\\Riot Games\\RiotClientInstalls.json and the valorant.live metadata.");
    }

    // Reads the Riot Client's own records. Nothing under the Riot or VALORANT folders is written.
    private static IEnumerable<(string Install, string Source)> RiotInstalls()
    {
        var programData = Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData);
        var metadata = Path.Combine(programData, "Riot Games", "Metadata", "valorant.live");
        if (Directory.Exists(metadata))
        {
            var preferred = Path.Combine(metadata, "valorant.live.product_settings.yaml");
            var files = Directory.GetFiles(metadata, "*.yaml")
                .OrderBy(path => string.Equals(path, preferred, StringComparison.OrdinalIgnoreCase) ? 0 : 1)
                .ThenBy(path => path, StringComparer.OrdinalIgnoreCase);
            foreach (var file in files)
            {
                string? install = null;
                try
                {
                    foreach (var line in File.ReadLines(file))
                    {
                        var trimmed = line.Trim();
                        if (!trimmed.StartsWith("product_install_full_path:", StringComparison.Ordinal))
                        {
                            continue;
                        }
                        install = trimmed["product_install_full_path:".Length..].Trim().Trim('"', '\'');
                        break;
                    }
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    continue;
                }
                if (!string.IsNullOrWhiteSpace(install))
                {
                    yield return (install, "Riot Client metadata");
                }
            }
        }

        var installsFile = Path.Combine(programData, "Riot Games", "RiotClientInstalls.json");
        if (!File.Exists(installsFile))
        {
            yield break;
        }
        JsonDocument document;
        try
        {
            document = JsonDocument.Parse(File.ReadAllBytes(installsFile));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException)
        {
            yield break;
        }
        using (document)
        {
            if (!TryProperty(document.RootElement, "associated_client", out var associated)
                || associated.ValueKind != JsonValueKind.Object)
            {
                yield break;
            }
            foreach (var product in associated.EnumerateObject())
            {
                if (product.Name.Contains("VALORANT", StringComparison.OrdinalIgnoreCase))
                {
                    yield return (product.Name, "Riot Client install records");
                }
            }
        }
    }

    private static string FullPath(string value, string setting)
    {
        try
        {
            return Path.GetFullPath(value.Trim().Trim('"'));
        }
        catch (Exception error) when (error is ArgumentException or NotSupportedException or PathTooLongException)
        {
            throw new InvalidOperationException($"{setting} is not a valid path: {value}", error);
        }
    }

    private static string ToPaksDirectory(string path)
    {
        var full = FullPath(path, "The VALORANT install path");
        var paks = Path.Combine(full, "ShooterGame", "Content", "Paks");
        if (Directory.Exists(paks))
        {
            return paks;
        }
        try
        {
            if (Directory.Exists(full) && Directory.EnumerateFiles(full, "*.utoc").Any())
            {
                return full;
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // The folder cannot be listed, so let the caller report the missing paks folder.
        }
        var leaf = Path.GetFileName(full.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        if (string.Equals(leaf, "Paks", StringComparison.OrdinalIgnoreCase))
        {
            return full;
        }
        return paks;
    }

    private static bool LooksLikeValorant(string path)
    {
        return path.Contains("VALORANT", StringComparison.OrdinalIgnoreCase)
            || path.Replace('\\', '/').Contains("ShooterGame/Content/Paks", StringComparison.OrdinalIgnoreCase);
    }

    private static (EGame Game, string Source) ResolveGame(FModelSettings? fmodel)
    {
        if (fmodel?.UeVersion is int version && fmodel.GameDirectory is { Length: > 0 } directory
            && LooksLikeValorant(directory))
        {
            return ((EGame)version, "FModel AppSettings.json");
        }
        return (DefaultGame, "built-in VALORANT default");
    }

    private static async Task<ResolvedKey> ResolveKeyAsync(HttpClient http, string endpoint,
        string cacheDirectory, FModelSettings? fmodel, int timeoutSeconds)
    {
        var failures = new List<string>();
        var configured = Environment.GetEnvironmentVariable("AIMVAL_AES_KEY");
        if (!string.IsNullOrWhiteSpace(configured))
        {
            if (IsAesKey(configured))
            {
                return new ResolvedKey(configured.Trim(), "AIMVAL_AES_KEY", null);
            }
            failures.Add("AIMVAL_AES_KEY is not a 64 character hex key");
        }
        else
        {
            failures.Add("AIMVAL_AES_KEY is not set");
        }

        // The cached response keeps the key and any dynamic key list for the next offline run.
        // It lives under the git ignored local assets layer and is never logged.
        var cacheFile = Path.Combine(cacheDirectory, "aes.json");
        try
        {
            var bytes = await GetBytesAsync(http, endpoint, "AES key", timeoutSeconds);
            var value = ParseKey(bytes, out var version);
            try
            {
                WriteCache(cacheFile, bytes);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                Console.Error.WriteLine($"Could not cache the AES key response at {cacheFile}: {error.Message}");
            }
            return new ResolvedKey(value, "uedb.dev", version);
        }
        catch (Exception error) when (IsSourceFailure(error))
        {
            failures.Add("uedb.dev: " + error.Message);
        }

        if (File.Exists(cacheFile))
        {
            try
            {
                var value = ParseKey(File.ReadAllBytes(cacheFile), out var version);
                return new ResolvedKey(value, "cache", version);
            }
            catch (Exception error) when (IsSourceFailure(error))
            {
                failures.Add($"cache {cacheFile}: {error.Message}");
            }
        }
        else
        {
            failures.Add($"cache {cacheFile} is missing");
        }

        if (fmodel?.MainKey is { } fmodelKey && IsAesKey(fmodelKey))
        {
            return new ResolvedKey(fmodelKey.Trim(), "FModel AppSettings.json", null);
        }
        failures.Add(fmodel == null
            ? "FModel AppSettings.json is missing"
            : "FModel AppSettings.json has no mainKey for its game directory");

        throw new InvalidOperationException(
            "Could not resolve the VALORANT AES key. " + string.Join("; ", failures)
            + ". Set AIMVAL_AES_KEY, allow https://uedb.dev, keep a cached response at "
            + cacheFile + ", or install FModel with VALORANT configured.");
    }

    private static async Task<ResolvedUsmap> ResolveUsmapAsync(HttpClient http, string endpoint,
        string cacheDirectory, FModelSettings? fmodel, int timeoutSeconds)
    {
        var failures = new List<string>();
        var configured = Environment.GetEnvironmentVariable("AIMVAL_USMAP");
        if (!string.IsNullOrWhiteSpace(configured))
        {
            var path = FullPath(configured, "AIMVAL_USMAP");
            if (File.Exists(path))
            {
                return new ResolvedUsmap(path, "AIMVAL_USMAP", null);
            }
            failures.Add($"AIMVAL_USMAP ({path}) does not exist");
        }
        else
        {
            failures.Add("AIMVAL_USMAP is not set");
        }

        string? version = null;
        try
        {
            var json = await GetBytesAsync(http, endpoint, "mappings", timeoutSeconds);
            using var document = JsonDocument.Parse(json);
            var root = document.RootElement;
            version = Text(root, "version");
            if (!TryProperty(root, "mappings", out var mappings) || mappings.ValueKind != JsonValueKind.Object
                || !TryProperty(mappings, "ZStandard", out var zstandard)
                || zstandard.ValueKind != JsonValueKind.String
                || string.IsNullOrWhiteSpace(zstandard.GetString()))
            {
                throw new InvalidDataException("the response has no mappings.ZStandard URL");
            }
            var url = zstandard.GetString()!;
            var name = Path.GetFileName(new Uri(url).LocalPath);
            if (string.IsNullOrWhiteSpace(name))
            {
                name = "VALORANT_zs.usmap";
            }
            // Keep the version in the cache name even when the download URL does not include it,
            // so a new version never reuses an older .usmap.
            if (version != null && !name.Contains(version, StringComparison.OrdinalIgnoreCase))
            {
                name = version + "_" + name;
            }
            name = string.Concat(name.Select(character =>
                Path.GetInvalidFileNameChars().Contains(character) ? '_' : character));
            var cached = Path.Combine(cacheDirectory, name);
            if (File.Exists(cached) && new FileInfo(cached).Length > 0)
            {
                return new ResolvedUsmap(cached, "cache", version);
            }
            var bytes = await GetBytesAsync(http, url, ".usmap", timeoutSeconds);
            if (bytes.Length == 0)
            {
                throw new InvalidDataException("the .usmap download was empty");
            }
            WriteCache(cached, bytes);
            return new ResolvedUsmap(cached, "uedb.dev", version);
        }
        catch (Exception error) when (IsSourceFailure(error))
        {
            failures.Add("uedb.dev: " + error.Message);
        }

        // A failed endpoint or download leaves the version unknown. Do not pair a cached .usmap
        // from an older version with a version string from the failed request.
        version = null;
        if (Directory.Exists(cacheDirectory))
        {
            var newest = NewestUsmap(cacheDirectory);
            if (newest != null)
            {
                return new ResolvedUsmap(newest, "cache", version);
            }
        }
        failures.Add($"no .usmap in the cache at {cacheDirectory}");

        foreach (var root in FModelSettings.MappingRoots())
        {
            var mappings = Path.Combine(root, "Output", ".data", "mappings");
            if (!Directory.Exists(mappings))
            {
                continue;
            }
            var newest = NewestUsmap(mappings);
            if (newest != null)
            {
                return new ResolvedUsmap(newest, "FModel mappings", null);
            }
        }
        failures.Add("FModel mappings folder has no .usmap");

        throw new InvalidOperationException(
            "Could not resolve a VALORANT .usmap. " + string.Join("; ", failures)
            + ". Set AIMVAL_USMAP, allow https://uedb.dev, keep a cached .usmap in "
            + cacheDirectory + ", or configure FModel mappings.");
    }

    private static string? NewestUsmap(string directory)
    {
        try
        {
            return Directory.GetFiles(directory, "*.usmap")
                .Where(path => new FileInfo(path).Length > 0)
                .OrderByDescending(File.GetLastWriteTimeUtc)
                .FirstOrDefault();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            return null;
        }
    }

    private static string ParseKey(byte[] bytes, out string? version)
    {
        using var document = JsonDocument.Parse(bytes);
        var root = document.RootElement;
        version = Text(root, "version");
        var key = Text(root, "mainKey");
        if (!IsAesKey(key))
        {
            throw new InvalidDataException("the response has no valid mainKey");
        }
        return key!.Trim();
    }

    private static bool IsAesKey(string? value)
    {
        if (string.IsNullOrWhiteSpace(value))
        {
            return false;
        }
        var text = value.Trim();
        if (text.Length == 66 && text.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
        {
            return text.AsSpan(2).ToString().All(Uri.IsHexDigit);
        }
        return text.Length == 64 && text.All(Uri.IsHexDigit);
    }

    private static async Task<byte[]> GetBytesAsync(HttpClient http, string url, string what,
        int timeoutSeconds)
    {
        try
        {
            using var response = await http.GetAsync(url);
            if (!response.IsSuccessStatusCode)
            {
                throw new HttpRequestException(
                    $"{what} request returned HTTP {(int)response.StatusCode}");
            }
            return await response.Content.ReadAsByteArrayAsync();
        }
        catch (OperationCanceledException)
        {
            throw new TimeoutException($"{what} request timed out after {timeoutSeconds} seconds");
        }
    }

    private static bool IsSourceFailure(Exception error)
    {
        return error is HttpRequestException or TimeoutException or OperationCanceledException
            or JsonException or InvalidDataException or UriFormatException
            or IOException or UnauthorizedAccessException or ArgumentException
            or NotSupportedException;
    }

    private static void WriteCache(string path, byte[] bytes)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var temporary = path + ".tmp";
        File.WriteAllBytes(temporary, bytes);
        File.Move(temporary, path, true);
    }

    private static bool TryProperty(JsonElement element, string name, out JsonElement value)
    {
        if (element.ValueKind == JsonValueKind.Object && element.TryGetProperty(name, out value))
        {
            return true;
        }
        if (element.ValueKind == JsonValueKind.Object)
        {
            foreach (var property in element.EnumerateObject())
            {
                if (string.Equals(property.Name, name, StringComparison.OrdinalIgnoreCase))
                {
                    value = property.Value;
                    return true;
                }
            }
        }
        value = default;
        return false;
    }

    private static string? Text(JsonElement element, string name)
    {
        return TryProperty(element, name, out var value) && value.ValueKind == JsonValueKind.String
            ? value.GetString()
            : null;
    }

    private sealed record ResolvedKey(string Value, string Source, string? Version);

    private sealed record ResolvedUsmap(string Path, string Source, string? Version);

    internal sealed record ResolvedInputs(string GameDirectory, string GameDirectorySource, EGame Game,
        string GameSource, string Key, string KeySource, string? KeyVersion, string Usmap,
        string UsmapSource, string? UsmapVersion, string CacheDirectory);

    // FModel is optional and its folders are read only. AIMVAL_FMODEL selects the folder used for
    // mappings, as before. Settings still come from the standard AppData folder, so the key and
    // game directory fallbacks work when a script points AIMVAL_FMODEL at FModel's app folder.
    internal sealed record FModelSettings(string Root, string SettingsPath, string? GameDirectory,
        int? UeVersion, string? MainKey)
    {
        public static FModelSettings? Find()
        {
            foreach (var root in SettingsRoots())
            {
                var settingsPath = Path.Combine(root, "AppSettings.json");
                if (!File.Exists(settingsPath))
                {
                    continue;
                }
                try
                {
                    using var document = JsonDocument.Parse(File.ReadAllBytes(settingsPath));
                    var settings = document.RootElement;
                    var gameDirectory = Text(settings, "GameDirectory");
                    if (gameDirectory == null || !TryProperty(settings, "PerDirectory", out var perDirectory)
                        || perDirectory.ValueKind != JsonValueKind.Object
                        || !TryProperty(perDirectory, gameDirectory, out var entry)
                        || entry.ValueKind != JsonValueKind.Object)
                    {
                        return new FModelSettings(root, settingsPath, gameDirectory, null, null);
                    }
                    int? ueVersion = null;
                    if (TryProperty(entry, "UeVersion", out var version)
                        && version.ValueKind == JsonValueKind.Number && version.TryGetInt32(out var value))
                    {
                        ueVersion = value;
                    }
                    string? mainKey = null;
                    if (TryProperty(entry, "AesKeys", out var keys) && keys.ValueKind == JsonValueKind.Object)
                    {
                        mainKey = Text(keys, "mainKey");
                    }
                    return new FModelSettings(root, settingsPath, gameDirectory, ueVersion, mainKey);
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException)
                {
                    // A broken settings file counts as absent. The remaining sources still work.
                }
            }
            return null;
        }

        private static IEnumerable<string> SettingsRoots()
        {
            var configured = Environment.GetEnvironmentVariable("AIMVAL_FMODEL");
            if (!string.IsNullOrWhiteSpace(configured))
            {
                yield return FullPath(configured, "AIMVAL_FMODEL");
            }
            foreach (var root in StandardRoots())
            {
                yield return root;
            }
        }

        public static IEnumerable<string> MappingRoots()
        {
            var configured = Environment.GetEnvironmentVariable("AIMVAL_FMODEL");
            if (!string.IsNullOrWhiteSpace(configured))
            {
                yield return FullPath(configured, "AIMVAL_FMODEL");
                yield break;
            }
            foreach (var root in StandardRoots())
            {
                yield return root;
            }
        }

        private static IEnumerable<string> StandardRoots()
        {
            yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "FModel");
            var repo = FindRepoRoot();
            if (repo != null)
            {
                yield return Path.Combine(repo, "FModel");
            }
        }
    }
}
