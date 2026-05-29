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

use protobuf::MessageFull;
use protobuf::rt::WireType;
use protobuf::well_known_types::any::Any;

use crate::reflection::codec::api::protobuf::IProtobufWriter;
use crate::reflection::codec::api::protobuf::ProtobufReader;
use crate::reflection::codec::api::protobuf::RpcWriter as ProtobufWriter;
use crate::reflection::message::error::MergeError;
use crate::reflection::message::map::MapField;
use crate::reflection::message::repeated::RepeatedField;
use crate::reflection::message::simple::SimpleField;
use crate::reflection::metadata::api::protobuf::FieldMetadata;
use crate::reflection::metadata::api::protobuf::MessageMetadata;
use crate::reflection::metadata::api::protobuf::SingularTypeMetadata;

/// A struct that can be used to represent a Protobuf message in-memory
#[derive(Debug, Clone, PartialEq)]
pub struct DynamicMessage {
    full_name: String,
    fields: HashMap<u32, DynamicMessageField>,
}

impl DynamicMessage {
    /// Create a new dynamic message with the given `full_name`
    pub(crate) fn new(full_name: String) -> Self {
        Self { full_name, fields: HashMap::new() }
    }

    /// Build a dynamic message corresponding to the 'Any' message type
    /// with the given `message_name` and `value`
    pub fn build_any_dynamic_message(message_name: &str, value: Vec<u8>) -> Self {
        let type_url_field = DynamicMessageField::Singular(SingularField::Simple(
            SimpleField::String(format!("type.googleapis.com/{message_name}")),
        ));
        let value_field =
            DynamicMessageField::Singular(SingularField::Simple(SimpleField::Bytes(value)));
        let mut fields = HashMap::new();
        fields.insert(1, type_url_field);
        fields.insert(2, value_field);
        Self { full_name: Any::descriptor().full_name().to_owned(), fields }
    }

    /// Create a default instance of the message
    pub fn create_default_instance(message_metadata: &MessageMetadata) -> Self {
        DynamicMessage::new(message_metadata.get_message_full_name().to_owned())
    }

    fn merge_field(
        &mut self,
        field_number: u32,
        message_field: DynamicMessageField,
    ) -> Result<(), MergeError> {
        let message_full_name = self.get_full_name().to_owned();
        match self.fields.entry(field_number) {
            std::collections::hash_map::Entry::Occupied(mut entry) => {
                entry.get_mut().merge(message_field, &message_full_name, field_number)?;
            }
            std::collections::hash_map::Entry::Vacant(entry) => {
                entry.insert(message_field);
            }
        }
        Ok(())
    }

    pub(crate) fn merge(
        &mut self,
        other_dynamic_message: DynamicMessage,
    ) -> Result<(), MergeError> {
        if self.get_full_name().ne(other_dynamic_message.get_full_name()) {
            return Err(MergeError {
                message_name: self.get_full_name().to_owned(),
                field_number: 0,
                source: anyhow::anyhow!(
                    "Attempting to merge messages with different names: Self is {:?}, other is {:?}",
                    self.get_full_name(),
                    other_dynamic_message.get_full_name()
                ),
            });
        }
        for (field_number, other_message_field) in other_dynamic_message.fields {
            self.merge_field(field_number, other_message_field)?;
        }
        Ok(())
    }

    /// Get dynamic message field with number `field_number`
    pub fn get_message_field(&self, field_number: &u32) -> Option<&DynamicMessageField> {
        self.fields.get(field_number)
    }

    /// Add a message field to the current message with the given `field_number`. If the message already
    /// has a field with the same number, the fields are merged together.
    pub fn add_field(
        &mut self,
        field_number: u32,
        message_field: DynamicMessageField,
    ) -> Result<(), MergeError> {
        self.merge_field(field_number, message_field)
    }

    /// Get the message name
    pub fn get_full_name(&self) -> &str {
        &self.full_name
    }

    fn num_fields(&self) -> usize {
        self.fields.len()
    }

    /// Serialize the dynamic message to a byte array
    pub fn write_to_bytes(&self) -> anyhow::Result<Vec<u8>> {
        let mut buffer = Vec::new();
        // we use a RPC writer since we don't need to prefix the message with a length
        let mut writer = ProtobufWriter::create_rpc_writer(&mut buffer);
        self.write_message(&mut writer)?;
        writer.finalize()?;
        Ok(buffer)
    }

    pub(crate) fn write_message_field(
        &self,
        field_number: u32,
        writer: &mut ProtobufWriter,
    ) -> anyhow::Result<()> {
        writer.write_tag(field_number, WireType::LengthDelimited)?;
        writer.start_length_delimited_message()?;
        self.write_message(writer)?;
        writer.end_length_delimited_message()
    }

    pub(crate) fn write_message(&self, writer: &mut ProtobufWriter) -> anyhow::Result<()> {
        for (field_number, dynamic_message_field) in &self.fields {
            dynamic_message_field.write_field(*field_number, writer)?;
        }
        Ok(())
    }

    /* Parsing */
    /// Parse a `DynamicMessage` from bytes
    pub fn parse_from_bytes(
        message_metadata: &MessageMetadata,
        bytes: &[u8],
    ) -> anyhow::Result<Self> {
        let mut reader = ProtobufReader::new(bytes);
        Self::parse_message_from_reader(message_metadata, &mut reader, -1)
    }

    /// Parse a `DynamicMessage` from bytes prefixed with the message's serialized length
    pub fn parse_from_bytes_length_delimited(
        message_metadata: &MessageMetadata,
        bytes: &[u8],
    ) -> anyhow::Result<Self> {
        let mut reader = ProtobufReader::new(bytes);
        let length = reader.read_raw_varint32()?;
        reader.push_limit(u64::from(length))?;
        Self::parse_message_from_reader(message_metadata, &mut reader, -1)
    }

    pub(crate) fn parse_message_field_from_reader(
        message_metadata: &MessageMetadata,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<Self> {
        if wire_type != WireType::LengthDelimited {
            anyhow::bail!(
                "Unexpected wire type, expected length delimited wire type for message, found {wire_type:?}"
            )
        }
        let length = reader.read_raw_varint32()?;
        Self::parse_message_from_reader(message_metadata, reader, i64::from(length))
    }

    pub(crate) fn parse_message_from_reader(
        message_metadata: &MessageMetadata,
        reader: &mut ProtobufReader,
        length: i64,
    ) -> anyhow::Result<Self> {
        let mut message = DynamicMessage::new(message_metadata.get_message_full_name().to_owned());
        let initial_reader_position = reader.pos();
        let mut read_bytes = 0;
        while !reader.eof()? && (length == -1 || read_bytes < length) {
            let Some(field_tag) = reader.read_raw_tag_or_eof()? else {
                anyhow::bail!("Unexpected EOF")
            };
            let wire_type = WireType::new(field_tag & 0x7).ok_or_else(|| {
                anyhow::anyhow!("Invalid wire type: {}. Field tag: {}", field_tag & 0x7, field_tag)
            })?;
            let field_number = field_tag >> 3;

            if let Some(field_metadata) = message_metadata.get_field_metadata(&field_number) {
                let message_field =
                    DynamicMessageField::parse_from_reader(field_metadata, reader, wire_type)?;
                message.add_field(field_number, message_field)?;
            } else {
                reader.skip_field(wire_type)?;
            }
            read_bytes = (reader.pos() - initial_reader_position) as i64;
        }
        if length != -1 && read_bytes != length {
            anyhow::bail!(
                "Length mismatch: expected to read {length} bytes, but read {read_bytes} bytes",
            )
        }
        Ok(message)
    }
}

/// Message field value
#[derive(Debug, Clone, PartialEq)]
pub enum DynamicMessageField {
    /// Singular field
    Singular(SingularField),
    /// Repeated field
    Repeated(RepeatedField),
    /// Map field
    Map(MapField),
}

/// Singular field value
#[derive(Debug, Clone, PartialEq)]
pub enum SingularField {
    /// Simple field
    Simple(SimpleField),
    /// Message field
    Message(Box<DynamicMessage>),
}

impl SingularField {
    pub(crate) fn get_type_string(&self) -> String {
        match self {
            SingularField::Simple(simple) => format!("{:?}", simple.get_type()),
            SingularField::Message(message) => message.get_full_name().to_string(),
        }
    }

    pub(crate) fn type_matches(&self, other: &SingularField) -> bool {
        match (self, other) {
            (SingularField::Simple(self_simple), SingularField::Simple(other_simple)) => {
                self_simple.get_type() == other_simple.get_type()
            }
            (SingularField::Message(self_message), SingularField::Message(other_message)) => {
                self_message.get_full_name().eq(other_message.get_full_name())
            }
            _ => false,
        }
    }

    pub(crate) fn merge(&mut self, other: SingularField) -> anyhow::Result<()> {
        match (self, other) {
            (
                SingularField::Simple(self_simple_field),
                SingularField::Simple(other_simple_field),
            ) => self_simple_field.merge(other_simple_field),
            (
                SingularField::Message(self_dynamic_message),
                SingularField::Message(other_dynamic_message),
            ) => self_dynamic_message
                .merge(*other_dynamic_message)
                .map_err(|source| anyhow::anyhow!("{}", source)),
            (self_singular_field, other_singular_field) => {
                anyhow::bail!(
                    "Attempting to merge singular fields of different types: Self is {:?}, other is {:?}",
                    self_singular_field.get_type_string(),
                    other_singular_field.get_type_string()
                )
            }
        }
    }

    pub(crate) fn write_singular_field(
        &self,
        field_number: u32,
        writer: &mut ProtobufWriter,
    ) -> anyhow::Result<()> {
        match self {
            SingularField::Simple(simple_field) => {
                simple_field.write_simple_field(field_number, writer)
            }
            SingularField::Message(message) => message.write_message_field(field_number, writer),
        }
    }

    pub(crate) fn parse_from_reader(
        singular_type_metadata: &SingularTypeMetadata,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<SingularField> {
        match singular_type_metadata {
            SingularTypeMetadata::Simple(simple_metadata) => Ok(SingularField::Simple(
                SimpleField::parse_from_reader(simple_metadata, reader, wire_type)?,
            )),
            SingularTypeMetadata::Message(message_metadata) => Ok(SingularField::Message(
                Box::new(DynamicMessage::parse_message_field_from_reader(
                    message_metadata,
                    reader,
                    wire_type,
                )?),
            )),
        }
    }
}

impl DynamicMessageField {
    fn get_type_for_error_msg(&self) -> String {
        match self {
            DynamicMessageField::Singular(singular_field) => {
                format!("Singular: {:?}", singular_field.get_type_string())
            }
            DynamicMessageField::Repeated(_) => "Repeated".to_owned(),
            DynamicMessageField::Map(_) => "Map".to_owned(),
        }
    }

    pub(crate) fn merge(
        &mut self,
        other_field: DynamicMessageField,
        message_name: &str,
        field_number: u32,
    ) -> Result<(), MergeError> {
        match (self, other_field) {
            (
                DynamicMessageField::Singular(self_singular_field),
                DynamicMessageField::Singular(other_singular_field),
            ) => self_singular_field.merge(other_singular_field).map_err(|source| MergeError {
                message_name: message_name.to_owned(),
                field_number,
                source,
            }),
            (
                DynamicMessageField::Repeated(self_repeated_field),
                DynamicMessageField::Repeated(other_repeated_field),
            ) => self_repeated_field.merge(other_repeated_field).map_err(|source| MergeError {
                message_name: message_name.to_owned(),
                field_number,
                source,
            }),
            (
                DynamicMessageField::Map(self_map_field),
                DynamicMessageField::Map(other_map_field),
            ) => self_map_field.merge(other_map_field).map_err(|source| MergeError {
                message_name: message_name.to_owned(),
                field_number,
                source,
            }),
            (self_field, other_field) => Err(MergeError {
                message_name: message_name.to_owned(),
                field_number,
                source: anyhow::anyhow!(
                    "Attempting to merge fields of different types: Self is {:?}, other is {:?}",
                    self_field.get_type_for_error_msg(),
                    other_field.get_type_for_error_msg()
                ),
            }),
        }
    }

    pub(crate) fn write_field(
        &self,
        field_number: u32,
        writer: &mut ProtobufWriter,
    ) -> anyhow::Result<()> {
        match self {
            DynamicMessageField::Singular(singular_field) => {
                singular_field.write_singular_field(field_number, writer)
            }
            DynamicMessageField::Repeated(repeated_field) => {
                repeated_field.write_repeated_field(field_number, writer)
            }
            DynamicMessageField::Map(map_field) => map_field.write_map_field(field_number, writer),
        }
    }

    fn parse_from_reader(
        field_metadata: &FieldMetadata,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<DynamicMessageField> {
        match field_metadata {
            FieldMetadata::Singular(singular_metadata) => Ok(DynamicMessageField::Singular(
                SingularField::parse_from_reader(singular_metadata, reader, wire_type)?,
            )),
            FieldMetadata::Repeated(singular_metadata) => Ok(DynamicMessageField::Repeated(
                RepeatedField::parse_from_reader(singular_metadata, reader, wire_type)?,
            )),
            FieldMetadata::Map(map_metadata) => Ok(DynamicMessageField::Map(
                MapField::parse_from_reader(map_metadata, reader, wire_type)?,
            )),
        }
    }
}

#[cfg(test)]
mod tests {
    use protobuf::reflect::{FileDescriptor, RuntimeType};

    use crate::reflection::message::repeated::SimpleRepeatedField;
    use crate::reflection::metadata::api::protobuf::MessageMetadataBuilder;

    use super::*;

    fn mock_file_descriptor(file_name: &str, file_content: &str) -> FileDescriptor {
        let temp_dir = tempfile::tempdir().unwrap();
        let tempfile = temp_dir.path().join(file_name);
        std::fs::write(&tempfile, file_content).unwrap();

        let file_descriptor_protos = protobuf_parse::Parser::new()
            .pure()
            .include(&temp_dir)
            .input(&tempfile)
            .parse_and_typecheck()
            .unwrap()
            .file_descriptors;

        FileDescriptor::new_dynamic(file_descriptor_protos[0].clone(), &[]).unwrap()
    }

    #[test]
    fn test_dynamic_message_new() {
        let full_name = "test.Message".to_string();
        let message = DynamicMessage::new(full_name.clone());
        assert_eq!(message.get_full_name(), &full_name);
        assert!(message.fields.is_empty());
    }

    #[test]
    fn test_singular_field_get_type_string() {
        let simple_field = SingularField::Simple(SimpleField::Int32(42));
        assert_eq!(simple_field.get_type_string(), "Int32");

        let message_field =
            SingularField::Message(Box::new(DynamicMessage::new("test.Nested".to_string())));
        assert_eq!(message_field.get_type_string(), "test.Nested");
    }

    #[test]
    fn test_singular_field_type_matches_simple() {
        let field1 = SingularField::Simple(SimpleField::Int32(100));
        let field2 = SingularField::Simple(SimpleField::Int32(200));
        let field3 = SingularField::Simple(SimpleField::Float(1.0));

        assert!(field1.type_matches(&field2));
        assert!(!field1.type_matches(&field3));
    }

    #[test]
    fn test_singular_field_type_matches_message() {
        let msg1 = DynamicMessage::new("test.MessageA".to_string());
        let msg2 = DynamicMessage::new("test.MessageA".to_string());
        let msg3 = DynamicMessage::new("test.MessageB".to_string());

        let field1 = SingularField::Message(Box::new(msg1));
        let field2 = SingularField::Message(Box::new(msg2));
        let field3 = SingularField::Message(Box::new(msg3));

        assert!(field1.type_matches(&field2));
        assert!(!field1.type_matches(&field3));
    }

    #[test]
    fn test_singular_field_type_matches_mixed() {
        let simple_field = SingularField::Simple(SimpleField::Bool(true));
        let message_field =
            SingularField::Message(Box::new(DynamicMessage::new("test.Message".to_string())));

        assert!(!simple_field.type_matches(&message_field));
        assert!(!message_field.type_matches(&simple_field));
    }

    #[test]
    fn test_merge_simple_field_succeeds() {
        let simple_field_one = SimpleField::Fixed32(1);
        let simple_field_two = SimpleField::Fixed32(2);

        let message_field_one =
            DynamicMessageField::Singular(SingularField::Simple(simple_field_one));
        let message_field_two =
            DynamicMessageField::Singular(SingularField::Simple(simple_field_two));

        let message_name = "test_message".to_owned();
        let field_number = 1;

        let mut dynamic_message = DynamicMessage::new(message_name);
        assert!(dynamic_message.merge_field(field_number, message_field_one.clone()).is_ok());

        assert_eq!(dynamic_message.num_fields(), 1);
        assert_eq!(dynamic_message.get_message_field(&field_number), Some(&message_field_one));

        assert!(dynamic_message.merge_field(field_number, message_field_two.clone()).is_ok());
        assert_eq!(dynamic_message.num_fields(), 1);

        assert_eq!(dynamic_message.get_message_field(&field_number), Some(&message_field_two));
    }

    #[test]
    fn test_merge_repeated_field_succeeds() {
        let repeated_field_one = RepeatedField::Simple(SimpleRepeatedField::Fixed32(vec![1]));
        let repeated_field_two = RepeatedField::Simple(SimpleRepeatedField::Fixed32(vec![2]));
        let expected_merged_repeated_field =
            RepeatedField::Simple(SimpleRepeatedField::Fixed32(vec![1, 2]));

        let message_field_one = DynamicMessageField::Repeated(repeated_field_one);
        let message_field_two = DynamicMessageField::Repeated(repeated_field_two);
        let expected_merged_field = DynamicMessageField::Repeated(expected_merged_repeated_field);

        let message_name = "test_message".to_owned();
        let field_number = 1;

        let mut dynamic_message = DynamicMessage::new(message_name);
        assert!(dynamic_message.merge_field(field_number, message_field_one.clone()).is_ok());

        assert_eq!(dynamic_message.num_fields(), 1);
        assert_eq!(dynamic_message.get_message_field(&field_number), Some(&message_field_one));

        assert!(dynamic_message.merge_field(field_number, message_field_two).is_ok());
        assert_eq!(dynamic_message.num_fields(), 1);

        assert_eq!(dynamic_message.get_message_field(&field_number), Some(&expected_merged_field));
    }

    #[test]
    fn test_merge_message_field_succeeds() {
        let mut message_field_one = DynamicMessage::new("test_submessage".to_owned());
        assert!(
            message_field_one
                .add_field(
                    1,
                    DynamicMessageField::Singular(SingularField::Simple(SimpleField::Bool(true)))
                )
                .is_ok()
        );
        assert!(
            message_field_one
                .add_field(
                    2,
                    DynamicMessageField::Repeated(RepeatedField::Simple(
                        SimpleRepeatedField::Float(vec![1.0, 2.0, 3.0,])
                    )),
                )
                .is_ok()
        );
        assert_eq!(message_field_one.num_fields(), 2);

        let mut message_field_two = DynamicMessage::new("test_submessage".to_owned());
        assert!(
            message_field_two
                .add_field(
                    1,
                    DynamicMessageField::Singular(SingularField::Simple(SimpleField::Bool(false)))
                )
                .is_ok()
        );
        assert!(
            message_field_two
                .add_field(
                    2,
                    DynamicMessageField::Repeated(RepeatedField::Simple(
                        SimpleRepeatedField::Float(vec![10.0, 20.0, 30.0,])
                    )),
                )
                .is_ok()
        );
        assert_eq!(message_field_two.num_fields(), 2);

        let message_field_one =
            DynamicMessageField::Singular(SingularField::Message(Box::new(message_field_one)));
        let message_field_two =
            DynamicMessageField::Singular(SingularField::Message(Box::new(message_field_two)));

        let mut dynamic_message = DynamicMessage::new("test_message".to_owned());
        assert!(dynamic_message.merge_field(1, message_field_one.clone()).is_ok());
        assert_eq!(dynamic_message.num_fields(), 1);
        assert!(dynamic_message.get_message_field(&1).is_some());

        assert!(dynamic_message.merge_field(1, message_field_two.clone()).is_ok());
        assert_eq!(dynamic_message.num_fields(), 1);
        assert!(dynamic_message.get_message_field(&1).is_some());

        let merged_message_field =
            dynamic_message.get_message_field(&1).expect("Merged message field should exist");
        let DynamicMessageField::Singular(SingularField::Message(merged_message_value)) =
            merged_message_field
        else {
            panic!("Merged message field should be a message field");
        };
        assert_eq!(merged_message_value.num_fields(), 2);
        assert_eq!(
            merged_message_value.get_message_field(&1),
            Some(&DynamicMessageField::Singular(SingularField::Simple(SimpleField::Bool(false))))
        );
        let DynamicMessageField::Repeated(repeated_field) =
            merged_message_value.get_message_field(&2).expect("Repeated field should exist")
        else {
            panic!("Repeated field should exist");
        };
        assert_eq!(repeated_field.len(), 6);
    }

    #[test]
    fn test_write_to_bytes() {
        let mut message = DynamicMessage::new("test.Message".to_string());
        message
            .add_field(
                1,
                DynamicMessageField::Singular(SingularField::Simple(SimpleField::Int32(150))),
            )
            .expect("Failed to add field");

        let bytes = message.write_to_bytes().unwrap();
        assert_eq!(bytes, vec![0x08, 0x96, 0x01]);
    }

    #[test]
    fn test_write_to_bytes_nested() {
        let mut inner = DynamicMessage::new("test.Inner".to_string());
        inner
            .add_field(
                1,
                DynamicMessageField::Singular(SingularField::Simple(SimpleField::Int32(150))),
            )
            .expect("Failed to add field");

        let mut outer = DynamicMessage::new("test.Outer".to_string());
        outer
            .add_field(2, DynamicMessageField::Singular(SingularField::Message(Box::new(inner))))
            .expect("Failed to add field");

        let bytes = outer.write_to_bytes().unwrap();
        // Field 2 (tag 0x12), length 3, payload 0x08 0x96 0x01
        assert_eq!(bytes, vec![0x12, 0x03, 0x08, 0x96, 0x01]);
    }

    #[test]
    fn test_write_to_bytes_multiple_fields() {
        let mut message = DynamicMessage::new("test.Message".to_string());
        message
            .add_field(
                1,
                DynamicMessageField::Singular(SingularField::Simple(SimpleField::Int32(150))),
            )
            .expect("Failed to add field");
        message
            .add_field(
                2,
                DynamicMessageField::Singular(SingularField::Simple(SimpleField::String(
                    "foo".to_string(),
                ))),
            )
            .expect("Failed to add field");

        let bytes = message.write_to_bytes().unwrap();
        // Field 1: 08 96 01
        // Field 2: 12 03 66 6f 6f
        // Order is not guaranteed due to HashMap storage of fields
        let expected1 = vec![0x08, 0x96, 0x01, 0x12, 0x03, 0x66, 0x6f, 0x6f];
        let expected2 = vec![0x12, 0x03, 0x66, 0x6f, 0x6f, 0x08, 0x96, 0x01];
        assert!(bytes == expected1 || bytes == expected2);
    }

    #[test]
    fn test_write_to_bytes_repeated_field() {
        let mut message = DynamicMessage::new("test.Message".to_string());
        message
            .add_field(
                1,
                DynamicMessageField::Repeated(RepeatedField::Simple(SimpleRepeatedField::Int32(
                    vec![1, 2],
                ))),
            )
            .expect("Failed to add field");

        let bytes = message.write_to_bytes().expect("Failed to serialize message to bytes");
        // Tag: 1 (00001) | WireType::LengthDelimited (010) -> 0x0A
        // Length: 2
        // Payload: 01 02
        assert_eq!(bytes, vec![0x0A, 0x02, 0x01, 0x02]);
    }

    #[test]
    fn test_write_to_bytes_map_field() {
        use crate::reflection::message::map::MapFieldContainer;
        let mut message = DynamicMessage::new("test.Message".to_string());
        let mut map_container = MapFieldContainer::new();
        map_container
            .insert(1, SingularField::Simple(SimpleField::Int32(2)))
            .expect("Failed to insert value");
        message.add_field(1, DynamicMessageField::Map(MapField::Int32(map_container))).unwrap();

        let bytes = message.write_to_bytes().expect("Failed to serialize message to bytes");
        // Tag: 0x0A, Length: 4, Key: 08 01, Value: 10 02
        assert_eq!(bytes, vec![0x0A, 0x04, 0x08, 0x01, 0x10, 0x02]);
    }

    #[test]
    fn test_build_any_dynamic_message() {
        let message_name = "test.Message";
        let value = vec![1, 2, 3, 4];
        let dynamic_message =
            DynamicMessage::build_any_dynamic_message(message_name, value.clone());

        assert_eq!(dynamic_message.get_full_name(), "google.protobuf.Any");
        assert_eq!(dynamic_message.num_fields(), 2);

        let type_url_field = dynamic_message.get_message_field(&1).expect("type_url field missing");
        if let DynamicMessageField::Singular(SingularField::Simple(SimpleField::String(type_url))) =
            type_url_field
        {
            assert_eq!(type_url, "type.googleapis.com/test.Message");
        } else {
            panic!("Unexpected type for type_url field");
        }

        let value_field = dynamic_message.get_message_field(&2).expect("value field missing");
        if let DynamicMessageField::Singular(SingularField::Simple(SimpleField::Bytes(bytes))) =
            value_field
        {
            assert_eq!(bytes, &value);
        } else {
            panic!("Unexpected type for value field");
        }
    }

    #[test]
    fn test_parse_message_from_reader_integration() {
        use crate::reflection::message::api::protobuf::{
            DynamicMessageField, MapField, RepeatedField, SimpleField, SimpleRepeatedField,
            SingularField,
        };

        let file_content = r#"
            syntax = "proto3";
            message TestMessage {
                int32 id = 1;
                string name = 2;
                repeated int32 values = 3;
                NestedMessage nested = 4;
                map<string, string> properties = 5;
            }
            message NestedMessage {
                bool active = 1;
            }
        "#;
        let file_descriptor = mock_file_descriptor("test_integration.proto", file_content);
        let message_descriptor = file_descriptor
            .message_by_full_name(".TestMessage")
            .expect("Message descriptor must be created");

        // Create a dynamic message using protobuf crate
        let mut message = message_descriptor.new_instance();

        // Set fields using reflection
        let id_field = message_descriptor.field_by_name("id").unwrap();
        id_field.set_singular_field(message.as_mut(), protobuf::reflect::ReflectValueBox::I32(123));

        let name_field = message_descriptor.field_by_name("name").unwrap();
        name_field.set_singular_field(
            message.as_mut(),
            protobuf::reflect::ReflectValueBox::String("test".to_string()),
        );

        let values_field = message_descriptor.field_by_name("values").unwrap();
        let mut repeated = values_field.mut_repeated(message.as_mut());
        repeated.push(protobuf::reflect::ReflectValueBox::I32(10));
        repeated.push(protobuf::reflect::ReflectValueBox::I32(20));

        let nested_field = message_descriptor.field_by_name("nested").unwrap();
        let RuntimeType::Message(nested_desc) = nested_field.singular_runtime_type() else {
            panic!("Unexpected field type for nested: {}", nested_field);
        };
        let mut nested_msg = nested_desc.new_instance();
        let active_field = nested_desc.field_by_name("active").unwrap();
        active_field.set_singular_field(
            nested_msg.as_mut(),
            protobuf::reflect::ReflectValueBox::Bool(true),
        );
        nested_field.set_singular_field(
            message.as_mut(),
            protobuf::reflect::ReflectValueBox::Message(nested_msg),
        );

        let properties_field = message_descriptor.field_by_name("properties").unwrap();
        let mut map = properties_field.mut_map(message.as_mut());
        map.insert(
            protobuf::reflect::ReflectValueBox::String("key1".to_string()),
            protobuf::reflect::ReflectValueBox::String("value1".to_string()),
        );

        // Serialize
        let bytes = message.write_to_bytes_dyn().unwrap();

        // Parse using MessageMetadata
        let metadata = MessageMetadataBuilder::new().build(&message_descriptor).unwrap();
        let mut reader = ProtobufReader::new(&bytes);
        let parsed_message =
            DynamicMessage::parse_message_from_reader(&metadata, &mut reader, -1).unwrap();

        // Verify id
        let id_field_num = 1;
        let field = parsed_message.get_message_field(&id_field_num).unwrap();
        if let DynamicMessageField::Singular(SingularField::Simple(SimpleField::Int32(val))) = field
        {
            assert_eq!(*val, 123);
        } else {
            panic!("Unexpected field type for id: {:?}", field);
        }

        // Verify name
        let name_field_num = 2;
        let field = parsed_message.get_message_field(&name_field_num).unwrap();
        if let DynamicMessageField::Singular(SingularField::Simple(SimpleField::String(val))) =
            field
        {
            assert_eq!(val, "test");
        } else {
            panic!("Unexpected field type for name: {:?}", field);
        }

        // Verify values
        let values_field_num = 3;
        let field = parsed_message.get_message_field(&values_field_num).unwrap();
        if let DynamicMessageField::Repeated(RepeatedField::Simple(SimpleRepeatedField::Int32(
            vals,
        ))) = field
        {
            assert_eq!(*vals, vec![10, 20]);
        } else {
            panic!("Unexpected field type for values: {:?}", field);
        }

        // Verify nested
        let nested_field_num = 4;
        let field = parsed_message.get_message_field(&nested_field_num).unwrap();
        if let DynamicMessageField::Singular(SingularField::Message(nested_msg)) = field {
            let active_field_num = 1;
            let active = nested_msg.get_message_field(&active_field_num).unwrap();
            if let DynamicMessageField::Singular(SingularField::Simple(SimpleField::Bool(val))) =
                active
            {
                assert!(val);
            } else {
                panic!("Unexpected field type for nested.active: {:?}", active);
            }
        } else {
            panic!("Unexpected field type for nested: {:?}", field);
        }

        // Verify map
        let properties_field_num = 5;
        let field = parsed_message.get_message_field(&properties_field_num).unwrap();
        if let DynamicMessageField::Map(MapField::String(map)) = field {
            let val = map.get(&"key1".to_string()).unwrap();
            if let SingularField::Simple(SimpleField::String(s)) = val {
                assert_eq!(s, "value1");
            } else {
                panic!("Unexpected value type for map entry: {:?}", val);
            }
        } else {
            panic!("Unexpected field type for properties: {:?}", field);
        }
    }
}
