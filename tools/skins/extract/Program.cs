// Headless VALORANT extractor for skin imports (reads the paks, never writes them).
//
// Usage:
//   list <regex>
//   json <regex> <outdir>
//   export <regex> <outdir> [actorx|gltf|ue]   textures to png, meshes to psk, glb or uemodel,
//                                               animations to psa (actorx) or ueanim
//   sounds <regex> <outdir>                    Wwise events to wem or ogg files
//
// The game directory, engine version and AES key come from FModel's AppSettings.json (the key is
// never printed). The usmap comes from AIMVAL_USMAP or the newest file under FModel's mappings.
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

if (args.Length < 2)
{
    Console.Error.WriteLine("list <regex> | json <regex> <outdir> | export <regex> <outdir> [actorx|gltf|ue]"
        + " | sounds <regex> <outdir>");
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

if (!GameStopped(force: true)) return 3;

var settingsPath = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
    "FModel", "AppSettings.json");
var settings = JsonDocument.Parse(File.ReadAllText(settingsPath)).RootElement;
var gameDir = settings.GetProperty("GameDirectory").GetString()!;
var per = settings.GetProperty("PerDirectory").GetProperty(gameDir);
var game = (EGame)per.GetProperty("UeVersion").GetInt32();
var key = per.GetProperty("AesKeys").GetProperty("mainKey").GetString()!;
var usmap = Environment.GetEnvironmentVariable("AIMVAL_USMAP");
if (string.IsNullOrEmpty(usmap))
{
    var mappings = Path.Combine(Environment.GetEnvironmentVariable("AIMVAL_FMODEL") ??
        Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "..", "FModel"), "Output", ".data", "mappings");
    usmap = Directory.GetFiles(mappings, "*.usmap")
        .OrderByDescending(File.GetLastWriteTimeUtc).FirstOrDefault();
}

await ZlibHelper.InitializeAsync();
await OodleHelper.InitializeAsync(Path.Combine(AppContext.BaseDirectory, OodleHelper.OodleFileName));
using var provider = new DefaultFileProvider(gameDir, SearchOption.TopDirectoryOnly,
    new VersionContainer(game), StringComparer.OrdinalIgnoreCase);
if (usmap != null)
{
    provider.MappingsContainer = new FileUsmapTypeMappingsProvider(usmap);
}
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

var pattern = new Regex(args[1], RegexOptions.IgnoreCase);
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
        await session.RunAsync(outDir, new ExportOptions(meshFormat: format));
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
