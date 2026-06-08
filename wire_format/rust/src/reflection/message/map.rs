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

use std::collections::HashMap;
use std::hash::Hash;

use protobuf::rt::WireType;

use crate::reflection::codec::api::protobuf::IProtobufWriter;
use crate::reflection::codec::api::protobuf::ProtobufReader;
use crate::reflection::codec::api::protobuf::RpcWriter;
use crate::reflection::message::dynamic_message::SingularField;
use crate::reflection::message::simple::SimpleField;
use crate::reflection::metadata::api::protobuf::MapKeyType;
use crate::reflection::metadata::api::protobuf::MapMetadata;

const MAP_KEY_FIELD_NUMBER: u32 = 1;
const MAP_VALUE_FIELD_NUMBER: u32 = 2;

/// Dynamic protobuf map field
#[derive(Debug, Clone, PartialEq)]
pub enum MapField {
    /// Map with Int32 key type
    Int32(MapFieldContainer<i32>),
    /// Map with Int64 key type
    Int64(MapFieldContainer<i64>),
    /// Map with Uint32 key type
    Uint32(MapFieldContainer<u32>),
    /// Map with Uint64 key type
    Uint64(MapFieldContainer<u64>),
    /// Map with Sint32 key type
    Sint32(MapFieldContainer<i32>),
    /// Map with Sint64 key type
    Sint64(MapFieldContainer<i64>),
    /// Map with Fixed32 key type
    Fixed32(MapFieldContainer<u32>),
    /// Map with Fixed64 key type
    Fixed64(MapFieldContainer<u64>),
    /// Map with Sfixed32 key type
    Sfixed32(MapFieldContainer<i32>),
    /// Map with Sfixed64 key type
    Sfixed64(MapFieldContainer<i64>),
    /// Map with Bool key type
    Bool(MapFieldContainer<bool>),
    /// Map with String key type
    String(MapFieldContainer<String>),
}

impl MapField {
    fn len(&self) -> usize {
        match self {
            MapField::Int32(container) => container.len(),
            MapField::Int64(container) => container.len(),
            MapField::Uint32(container) => container.len(),
            MapField::Uint64(container) => container.len(),
            MapField::Sint32(container) => container.len(),
            MapField::Sint64(container) => container.len(),
            MapField::Fixed32(container) => container.len(),
            MapField::Fixed64(container) => container.len(),
            MapField::Sfixed32(container) => container.len(),
            MapField::Sfixed64(container) => container.len(),
            MapField::Bool(container) => container.len(),
            MapField::String(container) => container.len(),
        }
    }

    // Merging a map field is equivalent to merging the underlying map entries. In particular, this
    // means that in the case of duplicate keys, the entry in `other_map_field` will overwrite the
    // entry in self.
    pub(crate) fn merge(&mut self, other_map_field: MapField) -> anyhow::Result<()> {
        match (self, other_map_field) {
            (MapField::Int32(self_int32_map), MapField::Int32(other_int32_map)) => {
                self_int32_map.merge(other_int32_map)
            }
            (MapField::Int64(self_int64_map), MapField::Int64(other_int64_map)) => {
                self_int64_map.merge(other_int64_map)
            }
            (MapField::Uint32(self_uint32_map), MapField::Uint32(other_uint32_map)) => {
                self_uint32_map.merge(other_uint32_map)
            }
            (MapField::Uint64(self_uint64_map), MapField::Uint64(other_uint64_map)) => {
                self_uint64_map.merge(other_uint64_map)
            }
            (MapField::Sint32(self_sint32_map), MapField::Sint32(other_sint32_map)) => {
                self_sint32_map.merge(other_sint32_map)
            }
            (MapField::Sint64(self_sint64_map), MapField::Sint64(other_sint64_map)) => {
                self_sint64_map.merge(other_sint64_map)
            }
            (MapField::Fixed32(self_fixed32_map), MapField::Fixed32(other_fixed32_map)) => {
                self_fixed32_map.merge(other_fixed32_map)
            }
            (MapField::Fixed64(self_fixed64_map), MapField::Fixed64(other_fixed64_map)) => {
                self_fixed64_map.merge(other_fixed64_map)
            }
            (MapField::Sfixed32(self_sfixed32_map), MapField::Sfixed32(other_sfixed32_map)) => {
                self_sfixed32_map.merge(other_sfixed32_map)
            }
            (MapField::Sfixed64(self_sfixed64_map), MapField::Sfixed64(other_sfixed64_map)) => {
                self_sfixed64_map.merge(other_sfixed64_map)
            }
            (MapField::Bool(self_bool_map), MapField::Bool(other_bool_map)) => {
                self_bool_map.merge(other_bool_map)
            }
            (MapField::String(self_string_map), MapField::String(other_string_map)) => {
                self_string_map.merge(other_string_map)
            }
            (self_map_field, other_map_field) => {
                anyhow::bail!(
                    "Attempting to merge map field with different types: Self is {:?}, other is {:?}",
                    self_map_field,
                    other_map_field
                )
            }
        }
    }

    pub(crate) fn write_map_field(
        &self,
        field_number: u32,
        writer: &mut RpcWriter,
    ) -> anyhow::Result<()> {
        match self {
            MapField::Int32(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_int32(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Int64(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_int64(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Uint32(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_uint32(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Uint64(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_uint64(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Sint32(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_sint32(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Sint64(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_sint64(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Fixed32(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_fixed32(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Fixed64(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_fixed64(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Sfixed32(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_sfixed32(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Sfixed64(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_sfixed64(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::Bool(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_bool(MAP_KEY_FIELD_NUMBER, *key)?)
                })?;
            }
            MapField::String(container) => {
                self.write_map_field_internal(container, field_number, writer, |writer, key| {
                    Ok(writer.write_string(MAP_KEY_FIELD_NUMBER, key)?)
                })?;
            }
        }
        Ok(())
    }

    fn write_map_field_internal<F, K>(
        &self,
        map_field_container: &MapFieldContainer<K>,
        field_number: u32,
        writer: &mut RpcWriter,
        key_writer: F,
    ) -> anyhow::Result<()>
    where
        F: Fn(&mut RpcWriter, &K) -> anyhow::Result<()>,
        K: Eq + Hash,
    {
        for (key, value) in map_field_container.get_map() {
            writer.write_tag(field_number, WireType::LengthDelimited)?;
            writer.start_length_delimited_message()?;

            key_writer(writer, key)?;
            value.write_singular_field(MAP_VALUE_FIELD_NUMBER, writer)?;

            writer.end_length_delimited_message()?;
        }
        Ok(())
    }

    /* Parsing */
    pub(crate) fn parse_from_reader(
        map_metadata: &MapMetadata,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<MapField> {
        // Map entries are serialized as a virtual message with 2 fields
        if wire_type != WireType::LengthDelimited {
            anyhow::bail!(
                "Unexpected wire type, expected length delimited wire type for map entry, found {wire_type:?}"
            )
        }
        let length = reader.read_raw_varint32()?;
        Self::parse_map_entry_from_reader(map_metadata, reader, i64::from(length))
    }

    fn parse_map_entry_from_reader(
        map_metadata: &MapMetadata,
        reader: &mut ProtobufReader,
        length: i64,
    ) -> anyhow::Result<Self> {
        let mut key_field: Option<SimpleField> = None;
        let mut value_field: Option<SingularField> = None;

        let initial_reader_position = reader.pos();
        let mut read_bytes = 0;
        while !reader.eof()? && read_bytes < length {
            let Some(field_tag) = reader.read_raw_tag_or_eof()? else {
                anyhow::bail!("Unexpected EOF")
            };
            let wire_type = WireType::new(field_tag & 0x7).ok_or_else(|| {
                anyhow::anyhow!("Invalid wire type: {}. Field tag: {}", field_tag & 0x7, field_tag)
            })?;
            let field_number = field_tag >> 3;

            if field_number == 1 {
                // read the key field
                let key: SimpleField = match map_metadata.get_key_metadata() {
                    MapKeyType::Int32 => SimpleField::Int32(reader.read_int32()?),
                    MapKeyType::Int64 => SimpleField::Int64(reader.read_int64()?),
                    MapKeyType::Uint32 => SimpleField::Uint32(reader.read_uint32()?),
                    MapKeyType::Uint64 => SimpleField::Uint64(reader.read_uint64()?),
                    MapKeyType::Sint32 => SimpleField::Sint32(reader.read_sint32()?),
                    MapKeyType::Sint64 => SimpleField::Sint64(reader.read_sint64()?),
                    MapKeyType::Fixed32 => SimpleField::Fixed32(reader.read_fixed32()?),
                    MapKeyType::Fixed64 => SimpleField::Fixed64(reader.read_fixed64()?),
                    MapKeyType::Sfixed32 => SimpleField::Sfixed32(reader.read_sfixed32()?),
                    MapKeyType::Sfixed64 => SimpleField::Sfixed64(reader.read_sfixed64()?),
                    MapKeyType::Bool => SimpleField::Bool(reader.read_bool()?),
                    MapKeyType::String => SimpleField::String(reader.read_string()?),
                };
                if let Some(ref mut existing_key_field) = key_field {
                    existing_key_field.merge(key)?;
                } else {
                    key_field = Some(key);
                }
            } else if field_number == 2 {
                // read the value field
                let value = SingularField::parse_from_reader(
                    map_metadata.get_value_metadata(),
                    reader,
                    wire_type,
                )?;
                if let Some(ref mut existing_value_field) = value_field {
                    existing_value_field.merge(value)?;
                } else {
                    value_field = Some(value);
                }
            } else {
                reader.skip_field(wire_type)?;
            }
            read_bytes = (reader.pos() - initial_reader_position) as i64;
        }

        if read_bytes != length {
            anyhow::bail!(
                "Length mismatch: expected to read {length} bytes, but read {read_bytes} bytes",
            )
        }
        Self::build_map_field(key_field, value_field)
    }

    fn build_map_field(
        key_field: Option<SimpleField>,
        value_field: Option<SingularField>,
    ) -> anyhow::Result<Self> {
        let Some(key_field) = key_field else { anyhow::bail!("Missing key for map entry") };
        let Some(value) = value_field else { anyhow::bail!("Missing value for map entry") };
        let map_field = match key_field {
            SimpleField::Int32(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Int32(map_field_container)
            }
            SimpleField::Int64(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Int64(map_field_container)
            }
            SimpleField::Uint32(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Uint32(map_field_container)
            }
            SimpleField::Uint64(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Uint64(map_field_container)
            }
            SimpleField::Sint32(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Sint32(map_field_container)
            }
            SimpleField::Sint64(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Sint64(map_field_container)
            }
            SimpleField::Fixed32(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Fixed32(map_field_container)
            }
            SimpleField::Fixed64(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Fixed64(map_field_container)
            }
            SimpleField::Sfixed32(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Sfixed32(map_field_container)
            }
            SimpleField::Sfixed64(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Sfixed64(map_field_container)
            }
            SimpleField::Bool(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::Bool(map_field_container)
            }
            SimpleField::String(key) => {
                let mut map_field_container = MapFieldContainer::new();
                map_field_container.insert(key, value)?;
                MapField::String(map_field_container)
            }
            _ => {
                anyhow::bail!("Internal error")
            }
        };
        Ok(map_field)
    }
}

/// Possible values for a protobuf map key
#[derive(Debug, Clone, PartialEq)]
pub struct MapFieldContainer<K: Eq + Hash> {
    map: HashMap<K, SingularField>,
}

impl<K: Eq + Hash> MapFieldContainer<K> {
    pub(crate) fn new() -> Self {
        Self { map: HashMap::new() }
    }

    /// Gets the value (if it exists) that corresponds to the given key.
    pub fn get(&self, key: &K) -> Option<&SingularField> {
        self.map.get(key)
    }

    /// Gets an immutable reference to the underlying map.
    pub fn get_map(&self) -> &HashMap<K, SingularField> {
        &self.map
    }

    pub(crate) fn merge(&mut self, other: MapFieldContainer<K>) -> anyhow::Result<()> {
        let self_existing_value = self.map.values().next();
        let other_existing_value = other.map.values().next();

        if let (Some(self_value), Some(other_value)) = (self_existing_value, other_existing_value) {
            if !self_value.type_matches(other_value) {
                anyhow::bail!(
                    "Trying to merge map field with value type {} into map field with existing value type {}",
                    other_value.get_type_string(),
                    self_value.get_type_string()
                );
            }
        }
        self.map.extend(other.map);
        Ok(())
    }

    /// Inserts a key-value pair into the map. This is the only way to add entries to the MapFieldContainer.
    pub fn insert(&mut self, key: K, value: SingularField) -> anyhow::Result<()> {
        if let Some(existing_value) = self.map.values().next() {
            if !existing_value.type_matches(&value) {
                anyhow::bail!(
                    "Trying to insert value with type {} into map with existing type {}",
                    value.get_type_string(),
                    existing_value.get_type_string()
                );
            }
        }
        self.map.insert(key, value);
        Ok(())
    }

    /// Removes a key-value pair from the map.
    pub fn remove(&mut self, key: &K) -> Option<SingularField> {
        self.map.remove(key)
    }

    /// Returns the number of key-value pairs in the map.
    pub fn len(&self) -> usize {
        self.map.len()
    }

    /// Returns true if the map is empty.
    pub fn is_empty(&self) -> bool {
        self.map.is_empty()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::reflection::codec::api::protobuf::RpcWriter;
    use crate::reflection::message::{
        dynamic_message::{DynamicMessage, SingularField},
        simple::SimpleField,
    };
    use crate::reflection::metadata::api::protobuf::{
        ProtobufSimpleType, SimpleMetadata, SingularTypeMetadata,
    };

    #[test]
    fn test_map_field_container_new() {
        let container: MapFieldContainer<i32> = MapFieldContainer::new();
        assert!(container.map.is_empty());
    }

    #[test]
    fn test_map_field_container_insert_and_get() {
        let mut container = MapFieldContainer::new();
        let key = 1;
        let value = SingularField::Simple(SimpleField::Int32(100));

        assert!(container.insert(key, value.clone()).is_ok());
        assert_eq!(container.len(), 1);
        assert_eq!(container.get(&key), Some(&value));
        assert_eq!(container.get(&2), None);
    }

    #[test]
    fn test_map_field_container_insert_type_mismatch_fails() {
        let mut container = MapFieldContainer::new();
        let value1 = SingularField::Simple(SimpleField::Int32(100));
        let value2 = SingularField::Simple(SimpleField::Float(200.0));

        assert!(container.insert(1, value1).is_ok());
        let result = container.insert(2, value2);
        assert!(result.is_err());
    }

    #[test]
    fn test_map_field_container_merge_type_mismatch_fails() {
        let mut container1 = MapFieldContainer::new();
        container1.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();

        let mut container2 = MapFieldContainer::new();
        container2.insert(2, SingularField::Simple(SimpleField::Float(200.0))).unwrap();

        let result = container1.merge(container2);
        assert!(result.is_err());
    }

    #[test]
    fn test_map_field_container_insert_message_type_mismatch_fails() {
        let mut container = MapFieldContainer::new();
        let msg1 = DynamicMessage::new("test.Message1".to_string());
        let msg2 = DynamicMessage::new("test.Message2".to_string());
        let value1 = SingularField::Message(Box::new(msg1));
        let value2 = SingularField::Message(Box::new(msg2));

        assert!(container.insert(1, value1).is_ok());
        let result = container.insert(2, value2);
        assert!(result.is_err());
    }

    #[test]
    fn test_map_field_container_merge() {
        let mut container1 = MapFieldContainer::new();
        container1.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();
        container1.insert(2, SingularField::Simple(SimpleField::Int32(200))).unwrap();

        let mut container2 = MapFieldContainer::new();
        container2.insert(2, SingularField::Simple(SimpleField::Int32(300))).unwrap(); // Overwrites
        container2.insert(3, SingularField::Simple(SimpleField::Int32(400))).unwrap();

        assert!(container1.merge(container2).is_ok());
        assert_eq!(container1.len(), 3);
        assert_eq!(container1.get(&1), Some(&SingularField::Simple(SimpleField::Int32(100))));
        assert_eq!(container1.get(&2), Some(&SingularField::Simple(SimpleField::Int32(300))));
        assert_eq!(container1.get(&3), Some(&SingularField::Simple(SimpleField::Int32(400))));
    }

    #[test]
    fn test_map_field_container_remove() {
        let mut container = MapFieldContainer::new();
        let key = 1;
        let value = SingularField::Simple(SimpleField::Int32(100));
        container.insert(key, value.clone()).unwrap();

        assert_eq!(container.len(), 1);
        let removed = container.remove(&key);
        assert_eq!(removed, Some(value));
        assert_eq!(container.len(), 0);
        assert_eq!(container.get(&key), None);

        let removed_again = container.remove(&key);
        assert_eq!(removed_again, None);
    }

    #[test]
    fn test_map_field_container_len() {
        let mut container = MapFieldContainer::new();
        assert_eq!(container.len(), 0);

        container.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();
        assert_eq!(container.len(), 1);

        container.insert(2, SingularField::Simple(SimpleField::Int32(200))).unwrap();
        assert_eq!(container.len(), 2);

        container.remove(&1);
        assert_eq!(container.len(), 1);

        container.remove(&2);
        assert_eq!(container.len(), 0);
    }

    #[test]
    fn test_merge_map_field_succeeds() {
        let mut container1 = MapFieldContainer::new();
        container1.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();
        container1.insert(2, SingularField::Simple(SimpleField::Int32(200))).unwrap();

        let mut container2 = MapFieldContainer::new();
        container2.insert(2, SingularField::Simple(SimpleField::Int32(300))).unwrap(); // Overwrites
        container2.insert(3, SingularField::Simple(SimpleField::Int32(400))).unwrap();

        let mut map_field_one = MapField::Int32(container1);
        let map_field_two = MapField::Int32(container2);

        assert!(map_field_one.merge(map_field_two).is_ok());
        assert_eq!(map_field_one.len(), 3);
    }

    #[test]
    fn test_merge_map_field_on_key_type_mismatch_fails() {
        let mut container1 = MapFieldContainer::new();
        container1.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();
        container1.insert(2, SingularField::Simple(SimpleField::Int32(200))).unwrap();

        let mut container2 = MapFieldContainer::new();
        container2.insert(2, SingularField::Simple(SimpleField::Int32(300))).unwrap();
        container2.insert(3, SingularField::Simple(SimpleField::Int32(400))).unwrap();

        let mut map_field_one = MapField::Int32(container1);
        let map_field_two = MapField::Sint32(container2);

        assert!(map_field_one.merge(map_field_two).is_err());
        assert_eq!(map_field_one.len(), 2);
    }

    #[test]
    fn test_merge_map_field_on_value_type_mismatch_fails() {
        let mut container1 = MapFieldContainer::new();
        container1.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();

        let mut container2 = MapFieldContainer::new();
        container2
            .insert(
                3,
                SingularField::Message(Box::new(DynamicMessage::new(
                    "test_message_two".to_owned(),
                ))),
            )
            .unwrap();

        let mut map_field_one = MapField::Int32(container1);
        let map_field_two = MapField::Int32(container2);

        assert!(map_field_one.merge(map_field_two).is_err());
        assert_eq!(map_field_one.len(), 1);
    }

    #[test]
    fn test_merge_map_field_on_simple_value_type_mismatch_fails() {
        let mut container1 = MapFieldContainer::new();
        container1.insert(1, SingularField::Simple(SimpleField::Int32(100))).unwrap();
        container1.insert(2, SingularField::Simple(SimpleField::Int32(200))).unwrap();

        let mut container2 = MapFieldContainer::new();
        container2.insert(2, SingularField::Simple(SimpleField::Fixed32(300))).unwrap();
        container2.insert(3, SingularField::Simple(SimpleField::Fixed32(400))).unwrap();

        let mut map_field_one = MapField::Int32(container1);
        let map_field_two = MapField::Int32(container2);

        assert!(map_field_one.merge(map_field_two).is_err());
        assert_eq!(map_field_one.len(), 2);
    }

    #[test]
    fn test_merge_map_field_on_message_value_type_mismatch_fails() {
        let mut container1 = MapFieldContainer::new();
        container1
            .insert(
                1,
                SingularField::Message(Box::new(DynamicMessage::new(
                    "test_message_one".to_owned(),
                ))),
            )
            .unwrap();
        container1
            .insert(
                2,
                SingularField::Message(Box::new(DynamicMessage::new(
                    "test_message_one".to_owned(),
                ))),
            )
            .unwrap();

        let mut container2 = MapFieldContainer::new();
        container2
            .insert(
                3,
                SingularField::Message(Box::new(DynamicMessage::new(
                    "test_message_two".to_owned(),
                ))),
            )
            .unwrap();
        container2
            .insert(
                4,
                SingularField::Message(Box::new(DynamicMessage::new(
                    "test_message_two".to_owned(),
                ))),
            )
            .unwrap();

        let mut map_field_one = MapField::Int32(container1);
        let map_field_two = MapField::Int32(container2);

        assert!(map_field_one.merge(map_field_two).is_err());
        assert_eq!(map_field_one.len(), 2);
    }

    #[test]
    fn test_write_map_field() {
        let cases = vec![
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(1, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Int32(c)
                },
                1,
                vec![0x0A, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(
                        "k".to_string(),
                        SingularField::Simple(SimpleField::String("v".to_string())),
                    )
                    .expect("Failed to insert");
                    MapField::String(c)
                },
                2,
                // Tag 2 (0x12), Length 6, Key (Tag 1, Len 1, 'k'), Value (Tag 2, Len 1, 'v')
                vec![0x12, 0x06, 0x0A, 0x01, 0x6B, 0x12, 0x01, 0x76],
            ),
            (MapField::Int32(MapFieldContainer::new()), 3, vec![]),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(1i64, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Int64(c)
                },
                4,
                vec![0x22, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(1u32, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Uint32(c)
                },
                5,
                vec![0x2A, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(1u64, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Uint64(c)
                },
                6,
                vec![0x32, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(-1, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Sint32(c)
                },
                7,
                vec![0x3A, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(-1i64, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Sint64(c)
                },
                8,
                vec![0x42, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(100u32, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Fixed32(c)
                },
                9,
                vec![0x4A, 0x07, 0x0D, 0x64, 0x00, 0x00, 0x00, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(100u64, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Fixed64(c)
                },
                10,
                vec![0x52, 0x0B, 0x09, 0x64, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(-1, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Sfixed32(c)
                },
                11,
                vec![0x5A, 0x07, 0x0D, 0xFF, 0xFF, 0xFF, 0xFF, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(-1i64, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Sfixed64(c)
                },
                12,
                vec![0x62, 0x0B, 0x09, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x10, 0x0A],
            ),
            (
                {
                    let mut c = MapFieldContainer::new();
                    c.insert(true, SingularField::Simple(SimpleField::Int32(10)))
                        .expect("Failed to insert");
                    MapField::Bool(c)
                },
                13,
                vec![0x6A, 0x04, 0x08, 0x01, 0x10, 0x0A],
            ),
        ];

        for (field, field_number, expected) in cases {
            let mut buffer = Vec::new();
            let mut writer = RpcWriter::create_rpc_writer(&mut buffer);
            field.write_map_field(field_number, &mut writer).expect("Failed to write map field");
            writer.finalize().expect("Failed to finalize writer");
            assert_eq!(buffer, expected, "Mismatch for {:?}", field);
        }
    }

    #[test]
    fn test_parse_map_entry_from_reader_succeeds() {
        let key_metadata = MapKeyType::Int32;
        let value_metadata =
            SingularTypeMetadata::Simple(SimpleMetadata::new(ProtobufSimpleType::String));
        let map_metadata = MapMetadata::new(key_metadata, value_metadata);

        // Key: 10, Value: "foo"
        // Field 1 (Key): 0x08 (Varint), 0x0A (10)
        // Field 2 (Value): 0x12 (LengthDelimited), 0x03 (Length), "foo"
        let bytes = vec![0x08, 0x0A, 0x12, 0x03, 0x66, 0x6f, 0x6f];
        let length = bytes.len() as i64;
        let mut reader = ProtobufReader::new(&bytes);

        let result = MapField::parse_map_entry_from_reader(&map_metadata, &mut reader, length);
        assert!(result.is_ok());

        let map_field = result.unwrap();
        if let MapField::Int32(container) = map_field {
            assert_eq!(container.len(), 1);
            let value = container.get(&10).expect("Key 10 should exist");
            if let SingularField::Simple(SimpleField::String(s)) = value {
                assert_eq!(s, "foo");
            } else {
                panic!("Expected String value");
            }
        } else {
            panic!("Expected MapField::Int32");
        }
    }

    #[test]
    fn test_parse_map_entry_missing_key_fails() {
        let key_metadata = MapKeyType::Int32;
        let value_metadata =
            SingularTypeMetadata::Simple(SimpleMetadata::new(ProtobufSimpleType::String));
        let map_metadata = MapMetadata::new(key_metadata, value_metadata);

        // Value: "foo" only
        let bytes = vec![0x12, 0x03, 0x66, 0x6f, 0x6f];
        let length = bytes.len() as i64;
        let mut reader = ProtobufReader::new(&bytes);

        let result = MapField::parse_map_entry_from_reader(&map_metadata, &mut reader, length);
        assert!(result.is_err());
        assert_eq!(result.unwrap_err().to_string(), "Missing key for map entry");
    }

    #[test]
    fn test_parse_map_entry_missing_value_fails() {
        let key_metadata = MapKeyType::Int32;
        let value_metadata =
            SingularTypeMetadata::Simple(SimpleMetadata::new(ProtobufSimpleType::String));
        let map_metadata = MapMetadata::new(key_metadata, value_metadata);

        // Key: 10 only
        let bytes = vec![0x08, 0x0A];
        let length = bytes.len() as i64;
        let mut reader = ProtobufReader::new(&bytes);

        let result = MapField::parse_map_entry_from_reader(&map_metadata, &mut reader, length);
        assert!(result.is_err());
        assert_eq!(result.unwrap_err().to_string(), "Missing value for map entry");
    }

    #[test]
    fn test_parse_map_entry_with_unknown_field_succeeds() {
        let key_metadata = MapKeyType::Int32;
        let value_metadata =
            SingularTypeMetadata::Simple(SimpleMetadata::new(ProtobufSimpleType::String));
        let map_metadata = MapMetadata::new(key_metadata, value_metadata);

        // Key: 10
        // Unknown Field 3: Varint 5
        // Value: "foo"
        let bytes = vec![
            0x08, 0x0A, // Key 10
            0x18, 0x05, // Field 3, value 5
            0x12, 0x03, 0x66, 0x6f, 0x6f, // Value "foo"
        ];
        let length = bytes.len() as i64;
        let mut reader = ProtobufReader::new(&bytes);

        let result = MapField::parse_map_entry_from_reader(&map_metadata, &mut reader, length);
        assert!(result.is_ok());

        let map_field = result.unwrap();
        if let MapField::Int32(container) = map_field {
            assert_eq!(container.len(), 1);
            assert!(container.get(&10).is_some());
        } else {
            panic!("Expected MapField::Int32");
        }
    }
}
