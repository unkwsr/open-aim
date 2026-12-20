use serde::{Deserialize, Serialize};
use thiserror::Error;

#[derive(Debug, Error)]
pub enum SkinPlanError {
    #[error("invalid skin registry json: {0}")]
    InvalidJson(#[from] serde_json::Error),
    #[error("missing skins array")]
    MissingSkinsArray,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct ValidatedSkinFamily {
    pub family: String,
    pub weapon: String,
    pub name: String,
    pub variants: Vec<String>,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct ValidatedSkinPlan {
    pub families: Vec<ValidatedSkinFamily>,
}

#[derive(Debug, Deserialize)]
struct RawRegistry {
    skins: Option<Vec<serde_json::Value>>,
}

#[derive(Debug, Deserialize)]
struct RawSkinEntry {
    family: String,
    weapon: String,
    #[serde(default)]
    name: Option<String>,
    variants: Vec<serde_json::Value>,
}

#[derive(Debug, Deserialize)]
struct RawVariant {
    id: String,
}

pub fn valid_id(id: &str) -> bool {
    !id.is_empty()
        && id
            .bytes()
            .all(|b| matches!(b, b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_'))
}

pub fn validate_registry_json(bytes: &[u8]) -> Result<ValidatedSkinPlan, SkinPlanError> {
    let raw: RawRegistry = serde_json::from_slice(bytes)?;
    let Some(skins) = raw.skins else {
        return Err(SkinPlanError::MissingSkinsArray);
    };

    let mut families = Vec::new();
    for (entry_idx, entry_val) in skins.into_iter().enumerate() {
        let entry: RawSkinEntry = match serde_json::from_value(entry_val) {
            Ok(v) => v,
            Err(_) => {
                eprintln!(
                    "Skipping skin registry entry skins[{entry_idx}]: invalid family, weapon, name or variants"
                );
                continue;
            }
        };

        if entry.family.is_empty() || entry.weapon.is_empty() {
            eprintln!(
                "Skipping skin registry entry skins[{entry_idx}]: invalid family, weapon or name"
            );
            continue;
        }

        let mut variants = Vec::new();
        for (var_idx, var_val) in entry.variants.into_iter().enumerate() {
            let variant: RawVariant = match serde_json::from_value(var_val) {
                Ok(v) => v,
                Err(_) => {
                    eprintln!(
                        "Skipping skin registry entry skins[{entry_idx}].variants[{var_idx}]: invalid id"
                    );
                    continue;
                }
            };
            if !valid_id(&variant.id) {
                eprintln!(
                    "Skipping skin registry entry skins[{entry_idx}].variants[{var_idx}]: invalid id"
                );
                continue;
            }
            variants.push(variant.id);
        }

        if !variants.is_empty() {
            families.push(ValidatedSkinFamily {
                family: entry.family,
                weapon: entry.weapon,
                name: entry.name.unwrap_or_default(),
                variants,
            });
        }
    }

    Ok(ValidatedSkinPlan { families })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn valid_id_checks() {
        assert!(valid_id("test-skin_01"));
        assert!(!valid_id(""));
        assert!(!valid_id("../x"));
        assert!(!valid_id("TestSkin"));
        assert!(!valid_id("a/b"));
    }

    #[test]
    fn skips_non_string_null_and_traversal() {
        let json = br#"{
            "skins": [
                {
                    "family": 7,
                    "weapon": "vandal",
                    "name": "Bad family",
                    "variants": [{"id": "bad-family-standard"}]
                },
                {
                    "family": "bad-name",
                    "weapon": "vandal",
                    "name": ["Bad name"],
                    "variants": [{"id": "bad-name-standard"}]
                },
                {
                    "family": "bad-id",
                    "weapon": "vandal",
                    "name": "Bad id",
                    "variants": [{"id": 5}]
                },
                {
                    "family": "null-name",
                    "weapon": "vandal",
                    "name": null,
                    "variants": [
                        {"id": "../x"},
                        {"id": "safe-standard"}
                    ]
                }
            ]
        }"#;

        let plan = validate_registry_json(json).unwrap();
        assert_eq!(plan.families.len(), 1);
        assert_eq!(plan.families[0].family, "null-name");
        assert_eq!(plan.families[0].name, "");
        assert_eq!(plan.families[0].variants, vec!["safe-standard".to_string()]);
    }

    #[test]
    fn rejects_malformed_and_missing_skins() {
        assert!(validate_registry_json(br#"{"skins": ["#).is_err());
        assert!(matches!(
            validate_registry_json(br#"{"skins": null}"#),
            Err(SkinPlanError::MissingSkinsArray)
        ));
    }
}
