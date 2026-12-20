// `index <outdir> [skin-regex]`: writes a deterministic VALORANT asset index as NDJSON for
// tools/asset_index/build.py. Reads the paks only.
//
// Records (one JSON object per line, "t" is the record type):
//   meta      version, file count, build time
//   pkg       every UE package: name (/Game/... form), file path
//   skin      skin primary asset: codename, root folder, weapon, display name, levels, chromas
//   level     level primary asset: index, display name, every asset it references
//   chroma    chroma primary asset: display name, swatch, chroma blueprint, material overrides
//   node      a package reached from a skin: main export class, distinct export classes
//   ref       package edge: from, to, kind (hard = import, soft = soft object path)
//   seed      skin to package edge: every package the dependency walk started from
//   reach     skin to package edge: every package the walk reached, with depth and parent
//
// The walk starts at every package under the skin folder plus every asset its level and
// chroma primary assets reference, then follows hard and soft references. Packages outside
// /Game, maps and the stop prefixes are recorded but not expanded.
using System.Reflection;
using System.Text.RegularExpressions;
using CUE4Parse.FileProvider;
using CUE4Parse.FileProvider.Objects;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.IO.Objects;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

internal static class AssetIndex
{
    private const int MaxDepth = 8;

    // Shared hubs a skin reaches through soft references that hold nothing skin specific.
    private static readonly string[] StopPrefixes =
    [
        "/Game/Maps/",
        "/Game/Environment/",
        "/Game/UI/",
        "/Game/Personalization/",
        "/Game/Gameplay/",
        "/Game/Characters/_Core/",
        "/Game/Equippables/_Core/Blueprints/",
        "/Game/Equippables/_Core/Equippable",
    ];

    private static readonly Regex PackagePath = new(
        @"^(?:(?<root>ShooterGame|Engine)/Content|(?:ShooterGame|Engine)/Plugins/(?:.+/)?(?<plugin>[^/]+)/Content)/(?<rest>.+)$",
        RegexOptions.Compiled);

    private static readonly Regex SkinPrimary = new(
        @"^/Game/Equippables/(?:Guns|Melee)/.+_PrimaryAsset$", RegexOptions.Compiled | RegexOptions.IgnoreCase);

    public static async Task<int> RunAsync(DefaultFileProvider provider, string outDir, string? skinFilter,
        string version, Func<bool, bool> gameStopped)
    {
        Directory.CreateDirectory(outDir);
        var target = Path.Combine(outDir, "index.ndjson");
        var temp = target + ".tmp";
        var filter = skinFilter is null ? null : new Regex(skinFilter, RegexOptions.IgnoreCase);
        var started = DateTime.UtcNow;

        // Package name <-> file, and package id -> name for IoStore imports.
        var byName = new Dictionary<string, GameFile>(StringComparer.OrdinalIgnoreCase);
        var byId = new Dictionary<ulong, string>();
        foreach (var file in provider.Files.Values)
        {
            if (!file.IsUePackage) continue;
            var name = UeName(file.PathWithoutExtension);
            if (name is null || byName.ContainsKey(name)) continue;
            byName[name] = file;
            byId[FPackageId.FromName(name).id] = name;
        }

        await using (var writer = new StreamWriter(temp, false, new System.Text.UTF8Encoding(false)))
        {
            void Emit(object record) => writer.WriteLine(JsonConvert.SerializeObject(record, Formatting.None));

            Emit(new { t = "meta", version, files = provider.Files.Count, packages = byName.Count,
                built = started.ToString("O") });
            foreach (var (name, file) in byName.OrderBy(pair => pair.Key, StringComparer.Ordinal))
            {
                Emit(new { t = "pkg", name, path = file.Path });
            }

            var nodes = new Dictionary<string, NodeInfo?>(StringComparer.OrdinalIgnoreCase);
            var weapons = new Dictionary<string, string?>(StringComparer.OrdinalIgnoreCase);
            var skins = 0;

            foreach (var name in byName.Keys.Where(key => SkinPrimary.IsMatch(key)).OrderBy(key => key,
                         StringComparer.Ordinal))
            {
                if (!gameStopped(false)) return 3;
                var cdo = await LoadDefaults(provider, byName, name);
                if (cdo?["Properties"] is not JObject props || props["Chromas"] is null || props["Levels"] is null)
                {
                    continue;
                }
                var root = name[..name.LastIndexOf('/')];
                var codename = root[(root.LastIndexOf('/') + 1)..];
                var uiName = await DisplayName(provider, byName, AssetPackage(props["UIData"]));
                if (filter != null && !filter.IsMatch(codename) && !filter.IsMatch(uiName ?? "")
                    && !filter.IsMatch(root))
                {
                    continue;
                }
                skins++;

                var equippable = AssetPackage(props["Equippable"]);
                if (equippable != null && !weapons.ContainsKey(equippable))
                {
                    var weaponCdo = await LoadDefaults(provider, byName, equippable);
                    weapons[equippable] = await DisplayName(provider, byName,
                        AssetPackage(weaponCdo?["Properties"]?["UIData"]));
                }
                var seeds = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var key in byName.Keys)
                {
                    if (key.StartsWith(root + "/", StringComparison.OrdinalIgnoreCase)) seeds.Add(key);
                }

                var levels = new List<string>();
                var index = 0;
                foreach (var level in AssetPackages(props["Levels"]))
                {
                    index++;
                    levels.Add(level);
                    var levelCdo = await LoadDefaults(provider, byName, level);
                    var levelProps = levelCdo?["Properties"] as JObject;
                    var refs = PackageRefs(levelProps).Where(byName.ContainsKey).Distinct().ToList();
                    seeds.UnionWith(refs);
                    var uiData = AssetPackage(levelProps?["UIData"]);
                    var uiCdo = await LoadDefaults(provider, byName, uiData);
                    Emit(new
                    {
                        t = "level", skin = name, level, index,
                        display = Text(uiCdo?["Properties"]?["DisplayName"]),
                        item = uiCdo?["Properties"]?["LevelItem"]?.ToString(),
                        refs,
                    });
                }

                var chromas = new List<string>();
                foreach (var chroma in AssetPackages(props["Chromas"]))
                {
                    chromas.Add(chroma);
                    var chromaCdo = await LoadDefaults(provider, byName, chroma);
                    var chromaProps = chromaCdo?["Properties"] as JObject;
                    var refs = PackageRefs(chromaProps).Where(byName.ContainsKey).Distinct().ToList();
                    seeds.UnionWith(refs);
                    var uiCdo = await LoadDefaults(provider, byName, AssetPackage(chromaProps?["UIData"]));
                    var blueprint = AssetPackage(chromaProps?["ChromaMeshOverrides"])
                        ?? refs.FirstOrDefault(r => r.EndsWith("_Chroma", StringComparison.OrdinalIgnoreCase));
                    var overrides = new Dictionary<string, List<string>>();
                    if (blueprint != null)
                    {
                        seeds.Add(blueprint);
                        var blueprintCdo = await LoadDefaults(provider, byName, blueprint);
                        if (blueprintCdo?["Properties"] is JObject chromaBlueprint)
                        {
                            foreach (var property in chromaBlueprint.Properties())
                            {
                                var materials = PackageRefs(property.Value).Distinct().ToList();
                                if (materials.Count > 0) overrides[property.Name] = materials;
                                seeds.UnionWith(materials.Where(byName.ContainsKey));
                            }
                        }
                    }
                    Emit(new
                    {
                        t = "chroma", skin = name, chroma,
                        display = Text(uiCdo?["Properties"]?["DisplayName"]),
                        swatch = ObjectPackage(uiCdo?["Properties"]?["Swatch"]),
                        blueprint, overrides, refs,
                    });
                }

                Emit(new
                {
                    t = "skin", name, codename, root,
                    weapon = equippable != null ? weapons[equippable] : null,
                    equippable,
                    display = uiName,
                    uiData = AssetPackage(props["UIData"]),
                    defaultChroma = AssetPackage(props["DefaultChroma"]),
                    levels, chromas,
                });

                foreach (var seed in seeds.OrderBy(s => s, StringComparer.Ordinal))
                {
                    Emit(new { t = "seed", skin = name, to = seed });
                    Emit(new { t = "reach", skin = name, to = seed, depth = 0, via = (string?)null });
                }

                // Breadth first over hard and soft references; nodes are shared across skins.
                var frontier = seeds.ToList();
                var visited = new HashSet<string>(seeds, StringComparer.OrdinalIgnoreCase);
                for (var depth = 0; depth < MaxDepth && frontier.Count > 0; depth++)
                {
                    var next = new List<string>();
                    foreach (var package in frontier)
                    {
                        if (!gameStopped(false)) return 3;
                        if (!nodes.TryGetValue(package, out var node))
                        {
                            node = ReadNode(provider, byName, byId, package);
                            nodes[package] = node;
                            if (node != null)
                            {
                                Emit(new { t = "node", name = package, main = node.MainClass, classes = node.Classes });
                                foreach (var to in node.Hard) Emit(new { t = "ref", from = package, to, kind = "hard" });
                                foreach (var to in node.Soft) Emit(new { t = "ref", from = package, to, kind = "soft" });
                            }
                        }
                        if (node == null || !Expands(package, node, root, codename)) continue;
                        foreach (var to in node.Hard.Concat(node.Soft))
                        {
                            if (byName.ContainsKey(to) && visited.Add(to))
                            {
                                next.Add(to);
                                Emit(new { t = "reach", skin = name, to, depth = depth + 1, via = package });
                            }
                        }
                    }
                    frontier = next;
                }
                await writer.FlushAsync();
                Console.Error.WriteLine($"skin {skins}: {uiName ?? codename} ({visited.Count} packages)");
            }
            Emit(new { t = "done", skins, nodes = nodes.Count, seconds = (DateTime.UtcNow - started).TotalSeconds });
        }
        File.Move(temp, target, true);
        Console.WriteLine($"Wrote {target}");
        return gameStopped(true) ? 0 : 3;
    }

    private sealed record NodeInfo(string? MainClass, List<string> Classes, List<string> Hard, List<string> Soft);

    // Inside the skin folder or a same codename folder outside other weapons' skin folders
    // (finishers, buddies, red dot attachments, VFX, streamed movies) every package expands. Elsewhere only render assets expand, so the walk
    // reaches shared textures, meshes and particle systems but not gameplay blueprints, which
    // lead to every other weapon.
    private static readonly HashSet<string> AssetClasses =
    [
        "Material", "MaterialInstanceConstant", "MaterialFunction", "MaterialFunctionInstance",
        "Texture2D", "TextureCube", "Texture2DArray", "VolumeTexture", "StaticMesh", "SkeletalMesh",
        "ParticleSystem", "NiagaraSystem", "NiagaraEmitter", "AnimSequence", "CurveFloat",
        "CurveLinearColor", "CurveVector", "PhysicsAsset",
    ];

    private static bool Expands(string package, NodeInfo node, string root, string codename)
    {
        if (!package.StartsWith("/Game/", StringComparison.OrdinalIgnoreCase)) return false;
        if (node.Classes.Any(c => c is "World" or "Level" or "MapBuildDataRegistry")) return false;
        // The chroma's kill banner blueprint lives under /Game/UI/ and holds the kill sounds.
        if (package.StartsWith("/Game/UI/InGame/KillBanner/" + codename + "/", StringComparison.OrdinalIgnoreCase))
        {
            return true;
        }
        if (StopPrefixes.Any(prefix => package.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))) return false;
        if (package.StartsWith(root + "/", StringComparison.OrdinalIgnoreCase)) return true;
        if (package.Contains("/" + codename + "/", StringComparison.OrdinalIgnoreCase)
            && (package.StartsWith("/Game/Equippables/Guns/Attachments/", StringComparison.OrdinalIgnoreCase)
                || (!package.StartsWith("/Game/Equippables/Guns/", StringComparison.OrdinalIgnoreCase)
                    && !package.StartsWith("/Game/Equippables/Melee/", StringComparison.OrdinalIgnoreCase))))
        {
            return true;
        }
        return node.MainClass != null && AssetClasses.Contains(node.MainClass);
    }

    private static NodeInfo? ReadNode(DefaultFileProvider provider, Dictionary<string, GameFile> byName,
        Dictionary<ulong, string> byId, string name)
    {
        if (!byName.TryGetValue(name, out var file)) return null;
        try
        {
            if (!provider.TryLoadPackage(file, out var loaded) || loaded is not AbstractUePackage package)
            {
                return null;
            }
            var shortName = name[(name.LastIndexOf('/') + 1)..];
            var classes = new List<string>();
            string? main = null;
            var hard = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            if (package is IoPackage io)
            {
                foreach (var export in io.ExportMap)
                {
                    var exportName = io.CreateFNameFromMappedName(export.ObjectName).Text;
                    var exportClass = io.ResolveObjectIndex(export.ClassIndex)?.Name.Text ?? "?";
                    if (!classes.Contains(exportClass)) classes.Add(exportClass);
                    if (exportName.Equals(shortName, StringComparison.OrdinalIgnoreCase)
                        || exportName.Equals(shortName + "_C", StringComparison.OrdinalIgnoreCase))
                    {
                        main ??= exportClass;
                    }
                }
                foreach (var id in ImportedIds(io))
                {
                    if (byId.TryGetValue(id, out var imported)) hard.Add(imported);
                }
            }
            else if (package is Package pak)
            {
                foreach (var export in pak.ExportMap)
                {
                    var exportClass = export.ClassName;
                    if (!classes.Contains(exportClass)) classes.Add(exportClass);
                    if (export.ObjectName.Text.Equals(shortName, StringComparison.OrdinalIgnoreCase)) main ??= exportClass;
                }
                foreach (var import in pak.ImportMap)
                {
                    if (import.ClassName.Text == "Package") hard.Add(import.ObjectName.Text);
                }
            }
            hard.Remove(name);
            var soft = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var entry in package.NameMap)
            {
                var text = entry.Name;
                if (text is null || text.Length < 3 || text[0] != '/') continue;
                var dot = text.IndexOf('.');
                var candidate = dot > 0 ? text[..dot] : text;
                if (!candidate.Equals(name, StringComparison.OrdinalIgnoreCase) && byName.ContainsKey(candidate)
                    && !hard.Contains(candidate))
                {
                    soft.Add(candidate);
                }
            }
            return new NodeInfo(main ?? classes.FirstOrDefault(), classes, hard.ToList(), soft.ToList());
        }
        catch (Exception error)
        {
            Console.Error.WriteLine($"FAIL {name}: {error.Message}");
            return null;
        }
    }

    // ImportedPackageIds sits on IoPackage's private base realm at the pinned CUE4Parse commit.
    private static FieldInfo? _realmsField;
    private static FieldInfo? _idsField;

    private static IEnumerable<ulong> ImportedIds(IoPackage package)
    {
        _realmsField ??= typeof(IoPackage).GetField("_realms", BindingFlags.Instance | BindingFlags.NonPublic);
        if (_realmsField?.GetValue(package) is Array { Length: > 0 } realms && realms.GetValue(0) is { } realm)
        {
            _idsField ??= realm.GetType().GetField("ImportedPackageIds",
                BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);
            if (_idsField?.GetValue(realm) is FPackageId[] ids) return ids.Select(id => id.id);
        }
        return package.ImportedPackages.Value.Where(p => p != null)
            .Select(p => FPackageId.FromName(p!.Name).id);
    }

    private static async Task<JObject?> LoadDefaults(DefaultFileProvider provider,
        Dictionary<string, GameFile> byName, string? name)
    {
        if (name is null || !byName.TryGetValue(name, out var file)) return null;
        try
        {
            var package = await provider.LoadPackageAsync(file);
            var json = JArray.FromObject(package.GetExports(), JsonSerializer.Create());
            return json.OfType<JObject>().FirstOrDefault(e =>
                       e["Name"]?.ToString().StartsWith("Default__", StringComparison.Ordinal) == true)
                   ?? json.OfType<JObject>().FirstOrDefault();
        }
        catch (Exception error)
        {
            Console.Error.WriteLine($"FAIL {name}: {error.Message}");
            return null;
        }
    }

    private static async Task<string?> DisplayName(DefaultFileProvider provider,
        Dictionary<string, GameFile> byName, string? uiData)
    {
        var cdo = await LoadDefaults(provider, byName, uiData);
        return Text(cdo?["Properties"]?["DisplayName"]);
    }

    private static string? Text(JToken? token) =>
        token?["LocalizedString"]?.ToString() ?? token?["SourceString"]?.ToString();

    // "/Game/A/B.B_C" or "/Game/A/B.0" -> "/Game/A/B".
    private static string? StripObject(string? path)
    {
        if (string.IsNullOrEmpty(path) || path[0] != '/') return null;
        var dot = path.IndexOf('.');
        return dot > 0 ? path[..dot] : path;
    }

    private static string? AssetPackage(JToken? token) => StripObject(token?["AssetPathName"]?.ToString());

    private static string? ObjectPackage(JToken? token) => StripObject(token?["ObjectPath"]?.ToString());

    private static IEnumerable<string> AssetPackages(JToken? token) =>
        token is JArray array ? array.Select(AssetPackage).OfType<string>() : [];

    private static IEnumerable<string> PackageRefs(JToken? token)
    {
        if (token is not JContainer container) yield break;
        foreach (var value in container.DescendantsAndSelf().OfType<JProperty>())
        {
            if (value.Name is "AssetPathName" or "ObjectPath" && StripObject(value.Value.ToString()) is { } package)
            {
                yield return package;
            }
        }
    }

    private static string? UeName(string pathWithoutExtension)
    {
        var match = PackagePath.Match(pathWithoutExtension);
        if (!match.Success) return null;
        var mount = match.Groups["plugin"].Success ? match.Groups["plugin"].Value
            : match.Groups["root"].Value == "Engine" ? "Engine" : "Game";
        return $"/{mount}/{match.Groups["rest"].Value}";
    }
}
