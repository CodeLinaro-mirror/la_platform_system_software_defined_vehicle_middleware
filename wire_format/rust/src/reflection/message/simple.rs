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

use protobuf::rt::WireType;

use crate::reflection::codec::api::protobuf::ProtobufReader;
use crate::reflection::codec::api::protobuf::RpcWriter;
use crate::reflection::metadata::api::protobuf::{ProtobufSimpleType, SimpleMetadata};

/// Dynamic protobuf simple field
#[derive(Debug, Clone, PartialEq)]
pub enum SimpleField {
    /// Double
    Double(f64),
    /// Float
    Float(f32),
    /// Int32
    Int32(i32),
    /// Int64
    Int64(i64),
    /// Uint32
    Uint32(u32),
    /// Uint64
    Uint64(u64),
    /// Sint32
    Sint32(i32),
    /// Sint64
    Sint64(i64),
    /// Fixed32
    Fixed32(u32),
    /// Fixed64
    Fixed64(u64),
    /// Sfixed32
    Sfixed32(i32),
    /// Sfixed64
    Sfixed64(i64),
    /// Bool
    Bool(bool),
    /// String
    String(String),
    /// Bytes
    Bytes(Vec<u8>),
    /// Enum
    Enum(i32),
}

impl SimpleField {
    // Merging a simple field overwrites the previous value according to the
    // `last one wins` rule
    pub(crate) fn merge(&mut self, other_simple_field: SimpleField) -> anyhow::Result<()> {
        match (self, other_simple_field) {
            (SimpleField::Double(self_double), SimpleField::Double(other_double)) => {
                *self_double = other_double;
            }
            (SimpleField::Float(self_float), SimpleField::Float(other_float)) => {
                *self_float = other_float;
            }
            (SimpleField::Int32(self_int32), SimpleField::Int32(other_int32)) => {
                *self_int32 = other_int32;
            }
            (SimpleField::Int64(self_int64), SimpleField::Int64(other_int64)) => {
                *self_int64 = other_int64;
            }
            (SimpleField::Uint32(self_uint32), SimpleField::Uint32(other_uint32)) => {
                *self_uint32 = other_uint32;
            }
            (SimpleField::Uint64(self_uint64), SimpleField::Uint64(other_uint64)) => {
                *self_uint64 = other_uint64;
            }
            (SimpleField::Sint32(self_sint32), SimpleField::Sint32(other_sint32)) => {
                *self_sint32 = other_sint32;
            }
            (SimpleField::Sint64(self_sint64), SimpleField::Sint64(other_sint64)) => {
                *self_sint64 = other_sint64;
            }
            (SimpleField::Fixed32(self_fixed32), SimpleField::Fixed32(other_fixed32)) => {
                *self_fixed32 = other_fixed32;
            }
            (SimpleField::Fixed64(self_fixed64), SimpleField::Fixed64(other_fixed64)) => {
                *self_fixed64 = other_fixed64;
            }
            (SimpleField::Sfixed32(self_sfixed32), SimpleField::Sfixed32(other_sfixed32)) => {
                *self_sfixed32 = other_sfixed32;
            }
            (SimpleField::Sfixed64(self_sfixed64), SimpleField::Sfixed64(other_sfixed64)) => {
                *self_sfixed64 = other_sfixed64;
            }
            (SimpleField::Bool(self_bool), SimpleField::Bool(other_bool)) => {
                *self_bool = other_bool;
            }
            (SimpleField::String(self_string), SimpleField::String(other_string)) => {
                *self_string = other_string;
            }
            (SimpleField::Bytes(self_bytes), SimpleField::Bytes(other_bytes)) => {
                *self_bytes = other_bytes;
            }
            (SimpleField::Enum(self_enum), SimpleField::Enum(other_enum)) => {
                *self_enum = other_enum;
            }
            (self_field_value, other_field_value) => {
                anyhow::bail!(
                    "Attempting to merge simple values with different types: Self type is {:?}, other type is {:?}",
                    self_field_value.get_type(),
                    other_field_value.get_type()
                )
            }
        }
        Ok(())
    }

    pub(crate) fn get_type(&self) -> ProtobufSimpleType {
        match self {
            SimpleField::Double(_) => ProtobufSimpleType::Double,
            SimpleField::Float(_) => ProtobufSimpleType::Float,
            SimpleField::Int32(_) => ProtobufSimpleType::Int32,
            SimpleField::Int64(_) => ProtobufSimpleType::Int64,
            SimpleField::Uint32(_) => ProtobufSimpleType::Uint32,
            SimpleField::Uint64(_) => ProtobufSimpleType::Uint64,
            SimpleField::Sint32(_) => ProtobufSimpleType::Sint32,
            SimpleField::Sint64(_) => ProtobufSimpleType::Sint64,
            SimpleField::Fixed32(_) => ProtobufSimpleType::Fixed32,
            SimpleField::Fixed64(_) => ProtobufSimpleType::Fixed64,
            SimpleField::Sfixed32(_) => ProtobufSimpleType::Sfixed32,
            SimpleField::Sfixed64(_) => ProtobufSimpleType::Sfixed64,
            SimpleField::Bool(_) => ProtobufSimpleType::Bool,
            SimpleField::String(_) => ProtobufSimpleType::String,
            SimpleField::Bytes(_) => ProtobufSimpleType::Bytes,
            SimpleField::Enum(_) => ProtobufSimpleType::Enum,
        }
    }

    pub(crate) fn write_simple_field(
        &self,
        field_number: u32,
        writer: &mut RpcWriter,
    ) -> anyhow::Result<()> {
        match self {
            SimpleField::Double(double) => writer.write_double(field_number, *double),
            SimpleField::Float(float) => writer.write_float(field_number, *float),
            SimpleField::Int32(int32) => writer.write_int32(field_number, *int32),
            SimpleField::Int64(int64) => writer.write_int64(field_number, *int64),
            SimpleField::Uint32(uint32) => writer.write_uint32(field_number, *uint32),
            SimpleField::Uint64(uint64) => writer.write_uint64(field_number, *uint64),
            SimpleField::Sint32(sint32) => writer.write_sint32(field_number, *sint32),
            SimpleField::Sint64(sint64) => writer.write_sint64(field_number, *sint64),
            SimpleField::Fixed32(fixed32) => writer.write_fixed32(field_number, *fixed32),
            SimpleField::Fixed64(fixed64) => writer.write_fixed64(field_number, *fixed64),
            SimpleField::Sfixed32(sfixed32) => writer.write_sfixed32(field_number, *sfixed32),
            SimpleField::Sfixed64(sfixed64) => writer.write_sfixed64(field_number, *sfixed64),
            SimpleField::Bool(bool) => writer.write_bool(field_number, *bool),
            SimpleField::String(string) => writer.write_string(field_number, string),
            SimpleField::Bytes(bytes) => writer.write_bytes(field_number, bytes),
            SimpleField::Enum(enum_value) => writer.write_enum(field_number, *enum_value),
        }
        .map_err(|e| anyhow::Error::msg(format!("Error serializing simple value - {e:?}")))
    }

    pub(crate) fn parse_from_reader(
        simple_metadata: &SimpleMetadata,
        reader: &mut ProtobufReader,
        actual_wire_type: WireType,
    ) -> anyhow::Result<Self> {
        match simple_metadata.get_field_type() {
            ProtobufSimpleType::Double => {
                if actual_wire_type != WireType::Fixed64 {
                    anyhow::bail!(
                        "Unexpected wire type, expected fixed64 wire type for double, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Double(reader.read_double()?))
            }
            ProtobufSimpleType::Float => {
                if actual_wire_type != WireType::Fixed32 {
                    anyhow::bail!(
                        "Unexpected wire type, expected fixed32 wire type for float, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Float(reader.read_float()?))
            }
            ProtobufSimpleType::Int32 => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for int32, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Int32(reader.read_int32()?))
            }
            ProtobufSimpleType::Int64 => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for int64, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Int64(reader.read_int64()?))
            }
            ProtobufSimpleType::Uint32 => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for uint32, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Uint32(reader.read_uint32()?))
            }
            ProtobufSimpleType::Uint64 => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for uint64, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Uint64(reader.read_uint64()?))
            }
            ProtobufSimpleType::Sint32 => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for sint32, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Sint32(reader.read_sint32()?))
            }
            ProtobufSimpleType::Sint64 => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for sint64, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Sint64(reader.read_sint64()?))
            }
            ProtobufSimpleType::Fixed32 => {
                if actual_wire_type != WireType::Fixed32 {
                    anyhow::bail!(
                        "Unexpected wire type, expected fixed32 wire type for fixed32, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Fixed32(reader.read_fixed32()?))
            }
            ProtobufSimpleType::Fixed64 => {
                if actual_wire_type != WireType::Fixed64 {
                    anyhow::bail!(
                        "Unexpected wire type, expected fixed64 wire type for fixed64, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Fixed64(reader.read_fixed64()?))
            }
            ProtobufSimpleType::Sfixed32 => {
                if actual_wire_type != WireType::Fixed32 {
                    anyhow::bail!(
                        "Unexpected wire type, expected fixed32 wire type for sfixed32, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Sfixed32(reader.read_sfixed32()?))
            }
            ProtobufSimpleType::Sfixed64 => {
                if actual_wire_type != WireType::Fixed64 {
                    anyhow::bail!(
                        "Unexpected wire type, expected fixed64 wire type for sfixed64, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Sfixed64(reader.read_sfixed64()?))
            }
            ProtobufSimpleType::Bool => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for bool, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Bool(reader.read_bool()?))
            }
            ProtobufSimpleType::Enum => {
                if actual_wire_type != WireType::Varint {
                    anyhow::bail!(
                        "Unexpected wire type, expected varint wire type for enum, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Enum(reader.read_int32()?))
            }
            ProtobufSimpleType::String => {
                if actual_wire_type != WireType::LengthDelimited {
                    anyhow::bail!(
                        "Unexpected wire type, expected length delimited wire type for string, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::String(reader.read_string()?))
            }
            ProtobufSimpleType::Bytes => {
                if actual_wire_type != WireType::LengthDelimited {
                    anyhow::bail!(
                        "Unexpected wire type, expected length delimited wire type for bytes, found {actual_wire_type:?}"
                    )
                }
                Ok(SimpleField::Bytes(reader.read_bytes()?))
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::reflection::codec::api::protobuf::RpcWriter;

    #[test]
    fn test_merge_simple_field_succeeds() {
        let map = vec![
            (SimpleField::Bool(false), SimpleField::Bool(true)),
            (SimpleField::Int32(1), SimpleField::Int32(2)),
            (SimpleField::Int64(1), SimpleField::Int64(2)),
            (SimpleField::Uint32(1), SimpleField::Uint32(2)),
            (SimpleField::Uint64(1), SimpleField::Uint64(2)),
            (SimpleField::Sint32(1), SimpleField::Sint32(2)),
            (SimpleField::Sint64(1), SimpleField::Sint64(2)),
            (SimpleField::Fixed32(1), SimpleField::Fixed32(2)),
            (SimpleField::Fixed64(1), SimpleField::Fixed64(2)),
            (SimpleField::Sfixed32(1), SimpleField::Sfixed32(2)),
            (SimpleField::Sfixed64(1), SimpleField::Sfixed64(2)),
            (SimpleField::String("1".to_owned()), SimpleField::String("2".to_owned())),
            (SimpleField::Bytes(vec![1]), SimpleField::Bytes(vec![2])),
            (SimpleField::Enum(1), SimpleField::Enum(2)),
        ];
        for (mut original, updated) in map {
            original.merge(updated.clone()).unwrap_or_else(|_| {
                panic!("Merging simple field of type {:?} should succeed", original.get_type())
            });
            assert_eq!(original, updated);
        }

        let mut simple_double_field = SimpleField::Double(1.0);
        let other_double_field = SimpleField::Double(2.0);
        simple_double_field.merge(other_double_field).unwrap();
        let SimpleField::Double(double_value) = simple_double_field else {
            panic!("Expected a double type, got {:?}", simple_double_field);
        };
        assert!(double_value > 1.5);

        let mut simple_float_field = SimpleField::Float(1.0);
        let other_float_field = SimpleField::Float(2.0);
        simple_float_field.merge(other_float_field).unwrap();
        let SimpleField::Float(float_value) = simple_float_field else {
            panic!("Expected a float type, got {:?}", simple_float_field);
        };
        assert!(float_value > 1.5);
    }

    #[test]
    fn test_merge_simple_field_on_mismatch_fails() {
        let values = vec![
            SimpleField::Double(1.0),
            SimpleField::Float(1.0),
            SimpleField::Bool(false),
            SimpleField::Int32(1),
            SimpleField::Int64(1),
            SimpleField::Uint32(1),
            SimpleField::Uint64(1),
            SimpleField::Sint32(1),
            SimpleField::Sint64(1),
            SimpleField::Fixed32(1),
            SimpleField::Fixed64(1),
            SimpleField::Sfixed32(1),
            SimpleField::Sfixed64(1),
            SimpleField::String("1".to_owned()),
            SimpleField::Bytes(vec![1]),
            SimpleField::Enum(1),
        ];
        for value_one in &values {
            for value_two in &values {
                if value_one.get_type() == value_two.get_type() {
                    continue;
                }
                let result = value_one.clone().merge(value_two.clone());
                assert!(result.is_err());
            }
        }
    }

    #[test]
    fn test_write_simple_field() {
        let cases = vec![
            (
                SimpleField::Double(1.0),
                1,
                vec![0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x3f],
            ),
            (SimpleField::Float(1.0), 2, vec![0x15, 0x00, 0x00, 0x80, 0x3f]),
            (SimpleField::Int32(150), 3, vec![0x18, 0x96, 0x01]),
            (SimpleField::Int64(150), 4, vec![0x20, 0x96, 0x01]),
            (SimpleField::Uint32(150), 5, vec![0x28, 0x96, 0x01]),
            (SimpleField::Uint64(150), 6, vec![0x30, 0x96, 0x01]),
            (SimpleField::Sint32(-1), 7, vec![0x38, 0x01]),
            (SimpleField::Sint64(-1), 8, vec![0x40, 0x01]),
            (SimpleField::Fixed32(100), 9, vec![0x4d, 0x64, 0x00, 0x00, 0x00]),
            (
                SimpleField::Fixed64(100),
                10,
                vec![0x51, 0x64, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
            ),
            (SimpleField::Sfixed32(-1), 11, vec![0x5d, 0xff, 0xff, 0xff, 0xff]),
            (
                SimpleField::Sfixed64(-1),
                12,
                vec![0x61, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff],
            ),
            (SimpleField::Bool(true), 13, vec![0x68, 0x01]),
            (SimpleField::String("foo".to_string()), 14, vec![0x72, 0x03, 0x66, 0x6f, 0x6f]),
            (SimpleField::Bytes(vec![0x01, 0x02]), 15, vec![0x7a, 0x02, 0x01, 0x02]),
            (SimpleField::Enum(1), 16, vec![0x80, 0x01, 0x01]),
        ];

        for (field, field_number, expected) in cases {
            let mut buffer = Vec::new();
            let mut writer = RpcWriter::create_rpc_writer(&mut buffer);
            field.write_simple_field(field_number, &mut writer).expect("Failed to write field");
            writer.finalize().expect("Failed to finalize writer");
            assert_eq!(buffer, expected, "Mismatch for {:?}", field);
        }
    }

    #[test]
    fn test_parse_from_reader_succeeds() {
        let cases = vec![
            (
                ProtobufSimpleType::Double,
                WireType::Fixed64,
                vec![0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x3f], // 1.0
                SimpleField::Double(1.0),
            ),
            (
                ProtobufSimpleType::Float,
                WireType::Fixed32,
                vec![0x00, 0x00, 0x80, 0x3f], // 1.0
                SimpleField::Float(1.0),
            ),
            (
                ProtobufSimpleType::Int32,
                WireType::Varint,
                vec![0x96, 0x01], // 150
                SimpleField::Int32(150),
            ),
            (
                ProtobufSimpleType::Int64,
                WireType::Varint,
                vec![0x96, 0x01], // 150
                SimpleField::Int64(150),
            ),
            (
                ProtobufSimpleType::Uint32,
                WireType::Varint,
                vec![0x96, 0x01], // 150
                SimpleField::Uint32(150),
            ),
            (
                ProtobufSimpleType::Uint64,
                WireType::Varint,
                vec![0x96, 0x01], // 150
                SimpleField::Uint64(150),
            ),
            (
                ProtobufSimpleType::Sint32,
                WireType::Varint,
                vec![0x01], // -1 (ZigZag encoded is 1)
                SimpleField::Sint32(-1),
            ),
            (
                ProtobufSimpleType::Sint64,
                WireType::Varint,
                vec![0x01], // -1 (ZigZag encoded is 1)
                SimpleField::Sint64(-1),
            ),
            (
                ProtobufSimpleType::Fixed32,
                WireType::Fixed32,
                vec![0x64, 0x00, 0x00, 0x00], // 100
                SimpleField::Fixed32(100),
            ),
            (
                ProtobufSimpleType::Fixed64,
                WireType::Fixed64,
                vec![0x64, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00], // 100
                SimpleField::Fixed64(100),
            ),
            (
                ProtobufSimpleType::Sfixed32,
                WireType::Fixed32,
                vec![0xff, 0xff, 0xff, 0xff], // -1
                SimpleField::Sfixed32(-1),
            ),
            (
                ProtobufSimpleType::Sfixed64,
                WireType::Fixed64,
                vec![0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff], // -1
                SimpleField::Sfixed64(-1),
            ),
            (
                ProtobufSimpleType::Bool,
                WireType::Varint,
                vec![0x01], // true
                SimpleField::Bool(true),
            ),
            (
                ProtobufSimpleType::Enum,
                WireType::Varint,
                vec![0x01], // 1
                SimpleField::Enum(1),
            ),
            (
                ProtobufSimpleType::String,
                WireType::LengthDelimited,
                vec![0x03, 0x66, 0x6f, 0x6f], // "foo"
                SimpleField::String("foo".to_string()),
            ),
            (
                ProtobufSimpleType::Bytes,
                WireType::LengthDelimited,
                vec![0x02, 0x01, 0x02], // [1, 2]
                SimpleField::Bytes(vec![0x01, 0x02]),
            ),
        ];

        for (field_type, wire_type, bytes, expected) in cases {
            let metadata = SimpleMetadata::new(field_type);
            let mut reader = ProtobufReader::new(&bytes);
            let result = SimpleField::parse_from_reader(&metadata, &mut reader, wire_type);
            assert!(result.is_ok(), "Failed to parse {:?}: {:?}", field_type, result.err());
            assert_eq!(result.unwrap(), expected);
        }
    }

    #[test]
    fn test_parse_from_reader_wrong_wire_type_fails() {
        let cases = vec![
            (ProtobufSimpleType::Double, WireType::Varint),
            (ProtobufSimpleType::Float, WireType::Varint),
            (ProtobufSimpleType::Int32, WireType::Fixed32),
            (ProtobufSimpleType::Int64, WireType::Fixed64),
            (ProtobufSimpleType::Uint32, WireType::Fixed32),
            (ProtobufSimpleType::Uint64, WireType::Fixed64),
            (ProtobufSimpleType::Sint32, WireType::Fixed32),
            (ProtobufSimpleType::Sint64, WireType::Fixed64),
            (ProtobufSimpleType::Fixed32, WireType::Varint),
            (ProtobufSimpleType::Fixed64, WireType::Varint),
            (ProtobufSimpleType::Sfixed32, WireType::Varint),
            (ProtobufSimpleType::Sfixed64, WireType::Varint),
            (ProtobufSimpleType::Bool, WireType::Fixed32),
            (ProtobufSimpleType::Enum, WireType::Fixed32),
            (ProtobufSimpleType::String, WireType::Varint),
            (ProtobufSimpleType::Bytes, WireType::Varint),
        ];

        for (field_type, wire_type) in cases {
            let metadata = SimpleMetadata::new(field_type);
            let mut reader = ProtobufReader::new(&[]);
            let result = SimpleField::parse_from_reader(&metadata, &mut reader, wire_type);
            assert!(
                result.is_err(),
                "Expected error for type {:?} with wire type {:?}",
                field_type,
                wire_type
            );
        }
    }
}
