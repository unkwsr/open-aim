use rand::Rng;
use serde::Deserialize;
use std::collections::{HashMap, HashSet};
use std::sync::LazyLock;

const MAPS_JSON: &str = include_str!("../../../data/maps.json");
const DUELS_JSON: &str = include_str!("../../../data/rulesets/duels.json");

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MapInfo {
    pub id: String,
    pub name: String,
    pub image: Option<String>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct WeaponInfo {
    pub id: String,
    pub random: bool,
    pub tier: Option<String>,
}

#[derive(Deserialize)]
struct MapsFile {
    maps: HashMap<String, MapEntry>,
}

#[derive(Deserialize)]
struct MapEntry {
    name: String,
}

#[derive(Deserialize)]
struct DuelsFile {
    loadouts: Vec<LoadoutEntry>,
}

#[derive(Deserialize)]
struct LoadoutEntry {
    name: String,
    weapons: Vec<String>,
}

struct Catalog {
    maps: HashMap<String, MapInfo>,
    map_ids: Vec<String>,
    map_names: HashMap<String, String>,
    weapon_tiers: HashMap<String, Vec<String>>,
    weapons: HashSet<String>,
}

static CATALOG: LazyLock<Catalog> = LazyLock::new(|| {
    let maps_file: MapsFile = serde_json::from_str(MAPS_JSON).expect("valid data/maps.json");
    let mut maps = HashMap::new();
    let mut map_ids = Vec::new();
    let mut map_names = HashMap::new();
    for (id, map) in maps_file.maps {
        let entry = MapInfo {
            id: id.clone(),
            name: map.name.clone(),
            image: Some(format!("/aim-maps/{id}.cover.webp")),
        };
        map_names.insert(map.name.to_lowercase(), id.clone());
        map_ids.push(id.clone());
        maps.insert(id, entry);
    }

    let duels_file: DuelsFile =
        serde_json::from_str(DUELS_JSON).expect("valid data/rulesets/duels.json");
    let mut weapon_tiers = HashMap::new();
    let mut weapons = HashSet::new();
    for loadout in duels_file.loadouts {
        for weapon in &loadout.weapons {
            weapons.insert(weapon.clone());
        }
        weapon_tiers.insert(loadout.name.to_lowercase(), loadout.weapons);
    }

    Catalog {
        maps,
        map_ids,
        map_names,
        weapon_tiers,
        weapons,
    }
});

pub fn map_info(value: &str) -> Option<MapInfo> {
    let key = value.trim().to_lowercase();
    if key.is_empty() {
        return None;
    }
    if key == "random" {
        return Some(MapInfo {
            id: "random".to_string(),
            name: "Random".to_string(),
            image: None,
        });
    }
    let id = if CATALOG.maps.contains_key(&key) {
        Some(&key)
    } else {
        CATALOG.map_names.get(&key)
    }?;
    CATALOG.maps.get(id).cloned()
}

pub fn random_map_id() -> Option<String> {
    if CATALOG.map_ids.is_empty() {
        return None;
    }
    let idx = rand::thread_rng().gen_range(0..CATALOG.map_ids.len());
    Some(CATALOG.map_ids[idx].clone())
}

pub fn weapon_info(value: &str) -> Option<WeaponInfo> {
    let key = value.trim().to_lowercase();
    if key == "any" {
        return Some(WeaponInfo {
            id: key,
            random: false,
            tier: None,
        });
    }
    if let Some(tier) = key.strip_prefix("random-") {
        if CATALOG.weapon_tiers.contains_key(tier) {
            return Some(WeaponInfo {
                id: key.clone(),
                random: true,
                tier: Some(tier.to_string()),
            });
        }
    }
    if CATALOG.weapons.contains(&key) {
        return Some(WeaponInfo {
            id: key,
            random: false,
            tier: None,
        });
    }
    None
}

pub fn random_weapon_id(tier: &str) -> Option<String> {
    let list = CATALOG.weapon_tiers.get(tier)?;
    if list.is_empty() {
        return None;
    }
    let idx = rand::thread_rng().gen_range(0..list.len());
    Some(list[idx].clone())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn maps_ids_and_aliases() {
        let bind = map_info("bind").expect("bind alias");
        assert_eq!(bind.id, "duality");
        assert_eq!(bind.name, "Bind");
        assert_eq!(bind.image.as_deref(), Some("/aim-maps/duality.cover.webp"));

        let haven = map_info("  HAVEN ").expect("haven alias");
        assert_eq!(haven.id, "triad");
        assert_eq!(haven.name, "Haven");

        let random = map_info("random").expect("random map");
        assert_eq!(random.id, "random");
        assert_eq!(random.image, None);

        assert!(map_info("").is_none());
        assert!(map_info("../map").is_none());
    }

    #[test]
    fn weapons_and_tiers() {
        let vandal = weapon_info("Vandal").expect("vandal");
        assert_eq!(vandal.id, "vandal");
        assert!(!vandal.random);

        let random_mid = weapon_info("random-mid").expect("random-mid");
        assert!(random_mid.random);
        assert_eq!(random_mid.tier.as_deref(), Some("mid"));

        assert!(weapon_info("random-unknown").is_none());
        assert!(weapon_info("knife").is_none());
    }
}
