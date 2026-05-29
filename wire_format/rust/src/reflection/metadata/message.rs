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
// limitations under the License

use std::collections::{HashMap, HashSet};

use protobuf::reflect::Syntax;
use protobuf::rt::WireType;

use crate::reflection::codec::api::protobuf::ProtobufReader;
use crate::reflection::message::api::protobuf::DynamicMessage;
use crate::reflection::message::api::protobuf::DynamicMessageField;
use crate::reflection::message::api::protobuf::SingularField;
use crate::reflection::metadata::map::MapMetadata;
use crate::reflection::metadata::repeated::parse_repeated_field;
use crate::reflection::metadata::simple::SimpleMetadata;

/// Protobuf Message metadata that contains information relevant to wire format de/serialization, message
/// full name, field names declared in the message and fields whose presence can be tracked
#[derive(Debug, Clone, Eq, PartialEq)]
pub struct MessageMetadata {
    // File's syntax, can either be proto2 or proto3
    pub(crate) syntax: Syntax,
    // Map from field number to the metadata associated with the field
    pub(crate) fields_metadata: HashMap<u32, FieldMetadata>,
    // Message's proto full name
    message_full_name: String,
    // Map from field name to the field number
    pub(crate) field_name_to_number: HashMap<String, u32>,
    // Set of fields declared within oneofs, plus message fields in proto3 syntax that track their
    // presence (singular message fields and `optional` fields)
    pub(crate) oneofs_and_proto3_presence_tracked_fields: HashSet<u32>,
}

/// Metadata for a message field
#[derive(Debug, Clone, Eq, PartialEq)]
pub enum FieldMetadata {
    /// Singular field
    Singular(SingularTypeMetadata),
    /// Repeated field
    Repeated(SingularTypeMetadata),
    /// Map field
    Map(Box<MapMetadata>),
}

impl FieldMetadata {
    fn parse_from_reader(
        &self,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<DynamicMessageField> {
        match self {
            FieldMetadata::Singular(singular_metadata) => Ok(DynamicMessageField::Singular(
                singular_metadata.parse_from_reader(reader, wire_type)?,
            )),
            FieldMetadata::Repeated(singular_metadata) => Ok(DynamicMessageField::Repeated(
                parse_repeated_field(reader, wire_type, singular_metadata)?,
            )),
            FieldMetadata::Map(map_metadata) => {
                Ok(DynamicMessageField::Map(map_metadata.parse_from_reader(reader, wire_type)?))
            }
        }
    }
}

/// Singular (non-repeated, non-map) metadata
#[derive(Debug, Clone, Eq, PartialEq)]
pub enum SingularTypeMetadata {
    /// Simple field type
    Simple(SimpleMetadata),
    /// Message field type
    Message(Box<MessageMetadata>),
}

impl SingularTypeMetadata {
    pub(crate) fn parse_from_reader(
        &self,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<SingularField> {
        match self {
            SingularTypeMetadata::Simple(simple_metadata) => {
                Ok(SingularField::Simple(simple_metadata.parse_from_reader(reader, wire_type)?))
            }
            SingularTypeMetadata::Message(message_metadata) => Ok(SingularField::Message(
                Box::new(message_metadata.parse_message_field_from_reader(reader, wire_type)?),
            )),
        }
    }
}

impl MessageMetadata {
    pub(crate) fn new(
        syntax: Syntax,
        message_full_name: String,
        fields_metadata: HashMap<u32, FieldMetadata>,
        field_name_to_number: HashMap<String, u32>,
        oneofs_and_proto3_presence_tracked_fields: HashSet<u32>,
    ) -> Self {
        Self {
            syntax,
            message_full_name,
            fields_metadata,
            field_name_to_number,
            oneofs_and_proto3_presence_tracked_fields,
        }
    }

    pub(crate) fn remove_field(&mut self, field_number: &u32) -> Option<FieldMetadata> {
        self.fields_metadata.remove(field_number)
    }

    /// Get metadata for field with number `field_number`
    pub fn get_field_metadata(&self, field_number: &u32) -> Option<&FieldMetadata> {
        self.fields_metadata.get(field_number)
    }

    /// Get metadata for field with name `field_name`
    pub fn get_field_metadata_by_name(&self, field_name: &str) -> Option<&FieldMetadata> {
        self.field_name_to_number
            .get(field_name)
            .and_then(|field_number| self.fields_metadata.get(field_number))
    }

    /// Get the field number for field with name `field_name`
    pub fn get_field_number(&self, field_name: &str) -> Option<&u32> {
        self.field_name_to_number.get(field_name)
    }

    /// Returns an iterator over all the fields' metadata along with their field number
    pub fn fields(&self) -> impl Iterator<Item = (&u32, &FieldMetadata)> {
        self.fields_metadata.iter()
    }

    /// Checks whether a field with number `field_number` tracks its presence in the message.
    /// Field presence is tracked for all oneofs, singular fields of all types in proto2 syntax,
    /// singular fields with an embedded message type in proto3 syntax and fields that have the
    /// `optional` label in proto3 syntax.
    pub fn is_field_presence_tracked(&self, field_number: &u32) -> bool {
        (self.syntax == Syntax::Proto2
            && self
                .get_field_metadata(field_number)
                .is_some_and(|field_metadata| matches!(field_metadata, FieldMetadata::Singular(_))))
            || (self.oneofs_and_proto3_presence_tracked_fields.contains(field_number))
    }

    /// Get the message's full name
    pub fn get_message_full_name(&self) -> &str {
        &self.message_full_name
    }

    /// Create a default instance of the message
    pub fn create_default_instance(&self) -> DynamicMessage {
        DynamicMessage::new(self.get_message_full_name().to_owned())
    }

    /// Parse a `DynamicMessage` from bytes
    pub fn parse_from_bytes(&self, bytes: &[u8]) -> anyhow::Result<DynamicMessage> {
        let mut reader = ProtobufReader::new(bytes);
        self.parse_message_from_reader(&mut reader, -1)
    }

    /// Parse a `DynamicMessage` from bytes prefixed with the message's serialized length
    pub fn parse_from_bytes_length_delimited(
        &self,
        bytes: &[u8],
    ) -> anyhow::Result<DynamicMessage> {
        let mut reader = ProtobufReader::new(bytes);
        let length = reader.read_raw_varint32()?;
        reader.push_limit(u64::from(length))?;
        self.parse_message_from_reader(&mut reader, -1)
    }

    pub(crate) fn parse_message_field_from_reader(
        &self,
        reader: &mut ProtobufReader,
        wire_type: WireType,
    ) -> anyhow::Result<DynamicMessage> {
        if wire_type != WireType::LengthDelimited {
            anyhow::bail!(
                "Unexpected wire type, expected length delimited wire type for message, found {wire_type:?}"
            )
        }
        let length = reader.read_raw_varint32()?;
        self.parse_message_from_reader(reader, i64::from(length))
    }

    pub(crate) fn parse_message_from_reader(
        &self,
        reader: &mut ProtobufReader,
        length: i64,
    ) -> anyhow::Result<DynamicMessage> {
        let mut message = DynamicMessage::new(self.get_message_full_name().to_owned());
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

            if let Some(field_metadata) = self.get_field_metadata(&field_number) {
                let message_field = field_metadata.parse_from_reader(reader, wire_type)?;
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

#[cfg(test)]
mod tests {
    use crate::reflection::metadata::builder::MessageMetadataBuilder;
    use protobuf::reflect::{FileDescriptor, RuntimeType};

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
        let parsed_message = metadata.parse_message_from_reader(&mut reader, -1).unwrap();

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
