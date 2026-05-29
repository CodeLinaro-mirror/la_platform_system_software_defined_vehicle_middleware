// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

use crate::reflection::metadata::field_type::ProtobufSimpleType;
use crate::reflection::metadata::message::SingularTypeMetadata;

/// Metadata for a map entry type. A map field is wire-format equivalent to a repeated message
/// field, where the message has 2 fields: a `key` field with number 1 and a `value` field
/// with number 2.
#[derive(Debug, Clone, Eq, PartialEq)]
pub struct MapMetadata {
    // A map's key type can only be a subset of scalar types
    key_metadata: MapKeyType,
    // A map's value type can only be a non-repeated type
    value_metadata: SingularTypeMetadata,
}

/// Types that can be used as map keys - these are all scalar types except floats, doubles and
/// bytes fields
#[derive(Debug, Clone, Copy, Eq, PartialEq)]
pub enum MapKeyType {
    /// Int32
    Int32,
    /// Int64
    Int64,
    /// Uint32
    Uint32,
    /// Uint64
    Uint64,
    /// Sint32
    Sint32,
    /// Sint64
    Sint64,
    /// Fixed32
    Fixed32,
    /// Fixed64
    Fixed64,
    /// Sfixed32
    Sfixed32,
    /// Sfixed64
    Sfixed64,
    /// Bool
    Bool,
    /// String
    String,
}

impl TryFrom<ProtobufSimpleType> for MapKeyType {
    type Error = anyhow::Error;

    fn try_from(value: ProtobufSimpleType) -> Result<Self, Self::Error> {
        match value {
            ProtobufSimpleType::Int32 => Ok(Self::Int32),
            ProtobufSimpleType::Int64 => Ok(Self::Int64),
            ProtobufSimpleType::Uint32 => Ok(Self::Uint32),
            ProtobufSimpleType::Uint64 => Ok(Self::Uint64),
            ProtobufSimpleType::Sint32 => Ok(Self::Sint32),
            ProtobufSimpleType::Sint64 => Ok(Self::Sint64),
            ProtobufSimpleType::Fixed32 => Ok(Self::Fixed32),
            ProtobufSimpleType::Fixed64 => Ok(Self::Fixed64),
            ProtobufSimpleType::Sfixed32 => Ok(Self::Sfixed32),
            ProtobufSimpleType::Sfixed64 => Ok(Self::Sfixed64),
            ProtobufSimpleType::Bool => Ok(Self::Bool),
            ProtobufSimpleType::String => Ok(Self::String),
            _ => {
                anyhow::bail!("Unsupported type for map key: {value:?}")
            }
        }
    }
}

impl MapMetadata {
    pub(crate) fn new(key_metadata: MapKeyType, value_metadata: SingularTypeMetadata) -> Self {
        Self { key_metadata, value_metadata }
    }

    /// Map key metadata
    pub fn get_key_metadata(&self) -> MapKeyType {
        self.key_metadata
    }

    /// Map value metadata
    pub fn get_value_metadata(&self) -> &SingularTypeMetadata {
        &self.value_metadata
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_try_from_protobuf_simple_type_to_map_key_type_succeeds() {
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Int32).unwrap(), MapKeyType::Int32);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Int64).unwrap(), MapKeyType::Int64);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Uint32).unwrap(), MapKeyType::Uint32);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Uint64).unwrap(), MapKeyType::Uint64);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Sint32).unwrap(), MapKeyType::Sint32);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Sint64).unwrap(), MapKeyType::Sint64);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Fixed32).unwrap(), MapKeyType::Fixed32);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Fixed64).unwrap(), MapKeyType::Fixed64);
        assert_eq!(
            MapKeyType::try_from(ProtobufSimpleType::Sfixed32).unwrap(),
            MapKeyType::Sfixed32
        );
        assert_eq!(
            MapKeyType::try_from(ProtobufSimpleType::Sfixed64).unwrap(),
            MapKeyType::Sfixed64
        );
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::Bool).unwrap(), MapKeyType::Bool);
        assert_eq!(MapKeyType::try_from(ProtobufSimpleType::String).unwrap(), MapKeyType::String);
    }

    #[test]
    fn test_try_from_protobuf_simple_type_to_map_key_type_fails() {
        let unsupported_types = vec![
            ProtobufSimpleType::Double,
            ProtobufSimpleType::Float,
            ProtobufSimpleType::Bytes,
            ProtobufSimpleType::Enum,
        ];

        for unsupported_type in unsupported_types {
            let result = MapKeyType::try_from(unsupported_type);
            assert!(result.is_err());
            assert_eq!(
                result.unwrap_err().to_string(),
                format!("Unsupported type for map key: {:?}", unsupported_type)
            );
        }
    }
}
