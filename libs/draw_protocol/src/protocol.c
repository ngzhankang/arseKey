#include <draw_protocol/protocol.h>

#include <string.h>

typedef struct DgWriter {
    uint8_t *output;
    size_t capacity;
    size_t position;
    bool valid;
} DgWriter;

typedef struct DgReader {
    const uint8_t *input;
    size_t length;
    size_t position;
    bool valid;
} DgReader;

static void dg_write_u16be(uint8_t *output, uint16_t value)
{
    output[0] = (uint8_t)(value >> 8u);
    output[1] = (uint8_t)value;
}

static void dg_write_u32be(uint8_t *output, uint32_t value)
{
    output[0] = (uint8_t)(value >> 24u);
    output[1] = (uint8_t)(value >> 16u);
    output[2] = (uint8_t)(value >> 8u);
    output[3] = (uint8_t)value;
}

static void dg_write_u64be(uint8_t *output, uint64_t value)
{
    for (size_t i = 0u; i < 8u; ++i) {
        output[i] = (uint8_t)(value >> ((7u - i) * 8u));
    }
}

static uint16_t dg_read_u16be(const uint8_t *input)
{
    return (uint16_t)(((uint16_t)input[0] << 8u) | input[1]);
}

static uint32_t dg_read_u32be(const uint8_t *input)
{
    return ((uint32_t)input[0] << 24u) |
        ((uint32_t)input[1] << 16u) |
        ((uint32_t)input[2] << 8u) |
        input[3];
}

static uint64_t dg_read_u64be(const uint8_t *input)
{
    uint64_t value = 0u;
    for (size_t i = 0u; i < 8u; ++i) {
        value = (value << 8u) | input[i];
    }
    return value;
}

static size_t dg_bounded_string_length(const char *text, size_t capacity)
{
    size_t length = 0u;
    if (text == NULL) {
        return capacity;
    }
    while (length < capacity && text[length] != '\0') {
        ++length;
    }
    return length;
}

static bool dg_writer_reserve(DgWriter *writer, size_t count)
{
    if (!writer->valid || count > writer->capacity - writer->position) {
        writer->valid = false;
        return false;
    }
    return true;
}

static void dg_writer_u8(DgWriter *writer, uint8_t value)
{
    if (dg_writer_reserve(writer, 1u)) {
        writer->output[writer->position++] = value;
    }
}

static void dg_writer_u16(DgWriter *writer, uint16_t value)
{
    if (dg_writer_reserve(writer, 2u)) {
        dg_write_u16be(writer->output + writer->position, value);
        writer->position += 2u;
    }
}

static void dg_writer_u32(DgWriter *writer, uint32_t value)
{
    if (dg_writer_reserve(writer, 4u)) {
        dg_write_u32be(writer->output + writer->position, value);
        writer->position += 4u;
    }
}

static void dg_writer_u64(DgWriter *writer, uint64_t value)
{
    if (dg_writer_reserve(writer, 8u)) {
        dg_write_u64be(writer->output + writer->position, value);
        writer->position += 8u;
    }
}

static void dg_writer_string(DgWriter *writer, const char *text, size_t text_capacity)
{
    size_t length = dg_bounded_string_length(text, text_capacity);
    if (length >= text_capacity || length > UINT16_MAX || !dg_writer_reserve(writer, 2u + length)) {
        writer->valid = false;
        return;
    }
    dg_writer_u16(writer, (uint16_t)length);
    if (writer->valid && length > 0u) {
        memcpy(writer->output + writer->position, text, length);
        writer->position += length;
    }
}

static bool dg_reader_reserve(DgReader *reader, size_t count)
{
    if (!reader->valid || count > reader->length - reader->position) {
        reader->valid = false;
        return false;
    }
    return true;
}

static uint8_t dg_reader_u8(DgReader *reader)
{
    if (!dg_reader_reserve(reader, 1u)) {
        return 0u;
    }
    return reader->input[reader->position++];
}

static uint16_t dg_reader_u16(DgReader *reader)
{
    if (!dg_reader_reserve(reader, 2u)) {
        return 0u;
    }
    uint16_t value = dg_read_u16be(reader->input + reader->position);
    reader->position += 2u;
    return value;
}

static uint32_t dg_reader_u32(DgReader *reader)
{
    if (!dg_reader_reserve(reader, 4u)) {
        return 0u;
    }
    uint32_t value = dg_read_u32be(reader->input + reader->position);
    reader->position += 4u;
    return value;
}

static uint64_t dg_reader_u64(DgReader *reader)
{
    if (!dg_reader_reserve(reader, 8u)) {
        return 0u;
    }
    uint64_t value = dg_read_u64be(reader->input + reader->position);
    reader->position += 8u;
    return value;
}

static void dg_reader_string(DgReader *reader, char *output, size_t capacity)
{
    uint16_t length = dg_reader_u16(reader);
    if (!reader->valid || capacity == 0u || length >= capacity || !dg_reader_reserve(reader, length)) {
        reader->valid = false;
        return;
    }
    if (length > 0u && memchr(reader->input + reader->position, '\0', length) != NULL) {
        reader->valid = false;
        return;
    }
    if (length > 0u) {
        memcpy(output, reader->input + reader->position, length);
        reader->position += length;
    }
    output[length] = '\0';
}

static TgResult dg_writer_result(const DgWriter *writer, size_t *length)
{
    if (!writer->valid || length == NULL) {
        return TG_ERR_INVALID;
    }
    *length = writer->position;
    return TG_OK;
}

static TgResult dg_reader_result(const DgReader *reader)
{
    return reader->valid && reader->position == reader->length ? TG_OK : TG_ERR_INVALID;
}

static void dg_encode_operation(DgWriter *writer, const DgDrawOperation *operation)
{
    if (operation == NULL || operation->patch_count == 0u || operation->patch_count > DG_DRAW_PATCH_MAX) {
        writer->valid = false;
        return;
    }
    dg_writer_u64(writer, operation->client_operation_id);
    dg_writer_u64(writer, operation->expected_canvas_revision);
    dg_writer_u16(writer, operation->patch_count);
    for (uint16_t i = 0u; i < operation->patch_count; ++i) {
        dg_writer_u16(writer, operation->patches[i].x);
        dg_writer_u16(writer, operation->patches[i].y);
        dg_writer_u8(writer, (uint8_t)operation->patches[i].cell.glyph);
        dg_writer_u8(writer, operation->patches[i].cell.color);
    }
}

static void dg_decode_operation(DgReader *reader, DgDrawOperation *operation)
{
    memset(operation, 0, sizeof(*operation));
    operation->client_operation_id = dg_reader_u64(reader);
    operation->expected_canvas_revision = dg_reader_u64(reader);
    operation->patch_count = dg_reader_u16(reader);
    if (!reader->valid || operation->patch_count == 0u || operation->patch_count > DG_DRAW_PATCH_MAX) {
        reader->valid = false;
        return;
    }
    for (uint16_t i = 0u; i < operation->patch_count; ++i) {
        operation->patches[i].x = dg_reader_u16(reader);
        operation->patches[i].y = dg_reader_u16(reader);
        operation->patches[i].cell.glyph = (char)dg_reader_u8(reader);
        operation->patches[i].cell.color = dg_reader_u8(reader);
    }
}

bool dg_protocol_header_valid(const DgProtocolHeader *header)
{
    return header != NULL &&
        header->magic == DG_PROTOCOL_MAGIC &&
        header->protocol_version == DG_PROTOCOL_VERSION &&
        header->message_type >= DG_MSG_C_HELLO &&
        header->message_type <= DG_MSG_C_END_GAME &&
        header->payload_length <= DG_PROTOCOL_PAYLOAD_MAX;
}

TgResult dg_protocol_encode_header(
    uint8_t output[DG_PROTOCOL_HEADER_SIZE],
    const DgProtocolHeader *header
)
{
    if (output == NULL || !dg_protocol_header_valid(header)) {
        return TG_ERR_INVALID;
    }
    dg_write_u32be(output, header->magic);
    dg_write_u16be(output + 4u, header->protocol_version);
    dg_write_u16be(output + 6u, header->message_type);
    dg_write_u32be(output + 8u, header->payload_length);
    dg_write_u64be(output + 12u, header->request_id);
    return TG_OK;
}

TgResult dg_protocol_decode_header(
    DgProtocolHeader *header,
    const uint8_t input[DG_PROTOCOL_HEADER_SIZE]
)
{
    if (header == NULL || input == NULL) {
        return TG_ERR_INVALID;
    }
    header->magic = dg_read_u32be(input);
    header->protocol_version = dg_read_u16be(input + 4u);
    header->message_type = dg_read_u16be(input + 6u);
    header->payload_length = dg_read_u32be(input + 8u);
    header->request_id = dg_read_u64be(input + 12u);
    return dg_protocol_header_valid(header) ? TG_OK : TG_ERR_INVALID;
}

TgResult dg_protocol_encode_frame(
    uint8_t *output,
    size_t output_capacity,
    size_t *output_length,
    DgMessageType message_type,
    uint64_t request_id,
    const uint8_t *payload,
    size_t payload_length
)
{
    if (output == NULL || output_length == NULL || payload_length > DG_PROTOCOL_PAYLOAD_MAX ||
        payload_length > output_capacity || DG_PROTOCOL_HEADER_SIZE > output_capacity - payload_length ||
        (payload_length > 0u && payload == NULL)) {
        return TG_ERR_INVALID;
    }
    DgProtocolHeader header = {
        DG_PROTOCOL_MAGIC,
        DG_PROTOCOL_VERSION,
        (uint16_t)message_type,
        (uint32_t)payload_length,
        request_id
    };
    TgResult result = dg_protocol_encode_header(output, &header);
    if (result != TG_OK) {
        return result;
    }
    if (payload_length > 0u) {
        memcpy(output + DG_PROTOCOL_HEADER_SIZE, payload, payload_length);
    }
    *output_length = DG_PROTOCOL_HEADER_SIZE + payload_length;
    return TG_OK;
}

TgResult dg_protocol_peek_frame(
    const uint8_t *input,
    size_t input_length,
    DgProtocolHeader *header,
    size_t *frame_length
)
{
    if (input == NULL || header == NULL || frame_length == NULL) {
        return TG_ERR_INVALID;
    }
    if (input_length < DG_PROTOCOL_HEADER_SIZE) {
        return TG_ERR_NOT_FOUND;
    }
    TgResult result = dg_protocol_decode_header(header, input);
    if (result != TG_OK) {
        return result;
    }
    size_t required = DG_PROTOCOL_HEADER_SIZE + header->payload_length;
    *frame_length = required;
    return input_length >= required ? TG_OK : TG_ERR_NOT_FOUND;
}

TgResult dg_protocol_encode_hello_request(
    uint8_t *output, size_t capacity, size_t *length, const DgHelloRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_string(&writer, message->display_name, sizeof(message->display_name));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_hello_request(
    DgHelloRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    dg_reader_string(&reader, message->display_name, sizeof(message->display_name));
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_hello_response(
    uint8_t *output, size_t capacity, size_t *length, const DgHelloResponse *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->connection_id);
    dg_writer_u64(&writer, message->account_id);
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_hello_response(
    DgHelloResponse *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->connection_id = dg_reader_u64(&reader);
    message->account_id = dg_reader_u64(&reader);
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_create_room(
    uint8_t *output, size_t capacity, size_t *length, const DgCreateRoomRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_string(&writer, message->room_name, sizeof(message->room_name));
    dg_writer_u32(&writer, message->min_players);
    dg_writer_u32(&writer, message->max_players);
    dg_writer_u8(&writer, message->is_public ? 1u : 0u);
    dg_writer_u8(&writer, (uint8_t)message->mode);
    dg_writer_u8(&writer, message->is_monochrome ? 1u : 0u);
    dg_writer_u32(&writer, message->max_drawing_submit_seconds);
    dg_writer_u32(&writer, message->max_prompt_submit_seconds);
    dg_writer_u16(&writer, message->canvas_width);
    dg_writer_u16(&writer, message->canvas_height);
    dg_writer_string(&writer, message->allowed_glyphs, sizeof(message->allowed_glyphs));
    dg_writer_string(&writer, message->prompt, sizeof(message->prompt));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_create_room(
    DgCreateRoomRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    dg_reader_string(&reader, message->room_name, sizeof(message->room_name));
    message->min_players = dg_reader_u32(&reader);
    message->max_players = dg_reader_u32(&reader);
    uint8_t is_public = dg_reader_u8(&reader);
    uint8_t mode = dg_reader_u8(&reader);
    uint8_t is_monochrome = dg_reader_u8(&reader);
    if (is_public > 1u || mode > DG_ROOM_MODE_GUESS || is_monochrome > 1u) {
        reader.valid = false;
    }
    message->is_public = is_public != 0u;
    message->mode = (DgRoomMode)mode;
    message->is_monochrome = is_monochrome != 0u;
    message->max_drawing_submit_seconds = dg_reader_u32(&reader);
    message->max_prompt_submit_seconds = dg_reader_u32(&reader);
    message->canvas_width = dg_reader_u16(&reader);
    message->canvas_height = dg_reader_u16(&reader);
    dg_reader_string(&reader, message->allowed_glyphs, sizeof(message->allowed_glyphs));
    dg_reader_string(&reader, message->prompt, sizeof(message->prompt));
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_room_command(
    uint8_t *output, size_t capacity, size_t *length, const DgRoomCommandRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_room_command(
    DgRoomCommandRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_draw(
    uint8_t *output, size_t capacity, size_t *length, const DgDrawRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_encode_operation(&writer, &message->operation);
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_draw(
    DgDrawRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    dg_decode_operation(&reader, &message->operation);
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_guess(
    uint8_t *output, size_t capacity, size_t *length, const DgGuessRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_writer_string(&writer, message->guess, sizeof(message->guess));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_guess(
    DgGuessRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    dg_reader_string(&reader, message->guess, sizeof(message->guess));
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_submit_prompt(
    uint8_t *output, size_t capacity, size_t *length, const DgSubmitPromptRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_writer_string(&writer, message->text, sizeof(message->text));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_submit_prompt(
    DgSubmitPromptRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    dg_reader_string(&reader, message->text, sizeof(message->text));
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_submit_drawing(
    uint8_t *output, size_t capacity, size_t *length, const DgSubmitDrawingRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_encode_operation(&writer, &message->operation);
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_submit_drawing(
    DgSubmitDrawingRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    dg_decode_operation(&reader, &message->operation);
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_join_room(
    uint8_t *output, size_t capacity, size_t *length, const DgJoinRoomRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_string(&writer, message->code, sizeof(message->code));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_join_room(
    DgJoinRoomRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    dg_reader_string(&reader, message->code, sizeof(message->code));
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_room_list(
    uint8_t *output, size_t capacity, size_t *length, const DgRoomListEntry *entries, size_t entry_count
)
{
    if (output == NULL || (entry_count > 0u && entries == NULL) || entry_count > UINT8_MAX) {
        return TG_ERR_INVALID;
    }
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u8(&writer, (uint8_t)entry_count);
    for (size_t i = 0u; i < entry_count; ++i) {
        dg_writer_string(&writer, entries[i].code, sizeof(entries[i].code));
        dg_writer_string(&writer, entries[i].room_name, sizeof(entries[i].room_name));
        dg_writer_u8(&writer, entries[i].participant_count);
        dg_writer_u32(&writer, entries[i].max_players);
        dg_writer_u8(&writer, (uint8_t)entries[i].mode);
    }
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_room_list(
    DgRoomListEntry *entries, size_t capacity, size_t *entry_count,
    const uint8_t *input, size_t length
)
{
    if (entries == NULL || entry_count == NULL || input == NULL) return TG_ERR_INVALID;
    memset(entries, 0, capacity * sizeof(*entries));
    DgReader reader = {input, length, 0u, true};
    uint8_t count = dg_reader_u8(&reader);
    if (count > capacity) {
        return TG_ERR_INVALID;
    }
    for (uint8_t i = 0u; reader.valid && i < count; ++i) {
        dg_reader_string(&reader, entries[i].code, sizeof(entries[i].code));
        dg_reader_string(&reader, entries[i].room_name, sizeof(entries[i].room_name));
        entries[i].participant_count = dg_reader_u8(&reader);
        entries[i].max_players = dg_reader_u32(&reader);
        uint8_t mode = dg_reader_u8(&reader);
        if (mode > DG_ROOM_MODE_GUESS) {
            reader.valid = false;
            break;
        }
        entries[i].mode = (DgRoomMode)mode;
    }
    *entry_count = count;
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_configure_room(
    uint8_t *output, size_t capacity, size_t *length, const DgConfigureRoomRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_writer_string(&writer, message->room_name, sizeof(message->room_name));
    dg_writer_u32(&writer, message->min_players);
    dg_writer_u32(&writer, message->max_players);
    dg_writer_u8(&writer, message->is_public ? 1u : 0u);
    dg_writer_u8(&writer, message->is_monochrome ? 1u : 0u);
    dg_writer_u32(&writer, message->max_drawing_submit_seconds);
    dg_writer_u32(&writer, message->max_prompt_submit_seconds);
    dg_writer_u16(&writer, message->canvas_width);
    dg_writer_u16(&writer, message->canvas_height);
    dg_writer_string(&writer, message->allowed_glyphs, sizeof(message->allowed_glyphs));
    dg_writer_string(&writer, message->prompt, sizeof(message->prompt));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_configure_room(
    DgConfigureRoomRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    dg_reader_string(&reader, message->room_name, sizeof(message->room_name));
    message->min_players = dg_reader_u32(&reader);
    message->max_players = dg_reader_u32(&reader);
    uint8_t is_public = dg_reader_u8(&reader);
    uint8_t is_monochrome = dg_reader_u8(&reader);
    if (is_public > 1u || is_monochrome > 1u) {
        reader.valid = false;
    }
    message->is_public = is_public != 0u;
    message->is_monochrome = is_monochrome != 0u;
    message->max_drawing_submit_seconds = dg_reader_u32(&reader);
    message->max_prompt_submit_seconds = dg_reader_u32(&reader);
    message->canvas_width = dg_reader_u16(&reader);
    message->canvas_height = dg_reader_u16(&reader);
    dg_reader_string(&reader, message->allowed_glyphs, sizeof(message->allowed_glyphs));
    dg_reader_string(&reader, message->prompt, sizeof(message->prompt));
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_kick_player(
    uint8_t *output, size_t capacity, size_t *length, const DgKickPlayerRequest *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_writer_u64(&writer, message->target_participant_id);
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_kick_player(
    DgKickPlayerRequest *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    message->target_participant_id = dg_reader_u64(&reader);
    return dg_reader_result(&reader);
}

static void dg_encode_submission_view(DgWriter *writer, const DgSubmissionView *view)
{
    dg_writer_u8(writer, (uint8_t)view->type);
    dg_writer_u64(writer, view->owner_participant_id);
    dg_writer_u8(writer, view->is_blank ? 1u : 0u);
    if (view->type == DG_WIRE_SUBMISSION_PROMPT) {
        dg_writer_string(writer, view->prompt_text, sizeof(view->prompt_text));
        return;
    }
    if (view->drawing.cells == NULL) {
        writer->valid = false;
        return;
    }
    dg_writer_u16(writer, view->drawing.width);
    dg_writer_u16(writer, view->drawing.height);
    dg_writer_u64(writer, view->drawing.revision);
    size_t cell_count = (size_t)view->drawing.width * view->drawing.height;
    for (size_t i = 0u; i < cell_count; ++i) {
        dg_writer_u8(writer, (uint8_t)view->drawing.cells[i].glyph);
        dg_writer_u8(writer, view->drawing.cells[i].color);
    }
}

static void dg_decode_submission_view(DgReader *reader, DgSubmissionView *view)
{
    memset(view, 0, sizeof(*view));
    uint8_t type = dg_reader_u8(reader);
    if (type > DG_WIRE_SUBMISSION_DRAWING) {
        reader->valid = false;
        return;
    }
    view->type = (DgWireSubmissionType)type;
    view->owner_participant_id = dg_reader_u64(reader);
    uint8_t is_blank = dg_reader_u8(reader);
    if (is_blank > 1u) {
        reader->valid = false;
        return;
    }
    view->is_blank = is_blank != 0u;
    if (view->type == DG_WIRE_SUBMISSION_PROMPT) {
        dg_reader_string(reader, view->prompt_text, sizeof(view->prompt_text));
        return;
    }
    uint16_t width = dg_reader_u16(reader);
    uint16_t height = dg_reader_u16(reader);
    uint64_t revision = dg_reader_u64(reader);
    size_t cell_count = (size_t)width * height;
    if (!reader->valid || width == 0u || height == 0u ||
        cell_count > (reader->length - reader->position) / 2u ||
        dg_canvas_init(&view->drawing, width, height) != TG_OK) {
        reader->valid = false;
        return;
    }
    for (size_t i = 0u; reader->valid && i < cell_count; ++i) {
        view->drawing.cells[i].glyph = (char)dg_reader_u8(reader);
        view->drawing.cells[i].color = dg_reader_u8(reader);
    }
    view->drawing.revision = revision;
}

TgResult dg_protocol_encode_room_snapshot(
    uint8_t *output, size_t capacity, size_t *length, const DgRoomSnapshot *message
)
{
    if (output == NULL || message == NULL ||
        message->participant_count > DG_ROOM_PLAYER_MAX ||
        message->thread_count > DG_ROOM_PLAYER_MAX) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_writer_string(&writer, message->room_name, sizeof(message->room_name));
    dg_writer_string(&writer, message->code, sizeof(message->code));
    dg_writer_u8(&writer, (uint8_t)message->mode);
    dg_writer_u8(&writer, (uint8_t)message->phase);
    dg_writer_u64(&writer, message->room_seq);
    dg_writer_u32(&writer, message->round);
    dg_writer_u32(&writer, message->total_rounds);
    dg_writer_u64(&writer, message->self_participant_id);
    dg_writer_u64(&writer, message->owner_participant_id);
    dg_writer_u64(&writer, message->drawer_participant_id);
    dg_writer_u8(&writer, message->participant_count);
    for (uint8_t i = 0u; i < message->participant_count; ++i) {
        const DgParticipantView *participant = &message->participants[i];
        dg_writer_u64(&writer, participant->participant_id);
        dg_writer_u64(&writer, participant->account_id);
        dg_writer_string(&writer, participant->display_name, sizeof(participant->display_name));
        dg_writer_u32(&writer, participant->score);
        dg_writer_u8(&writer, participant->connected ? 1u : 0u);
    }

    bool has_canvas = message->canvas.cells != NULL;
    dg_writer_u8(&writer, has_canvas ? 1u : 0u);
    if (has_canvas) {
        dg_writer_u16(&writer, message->canvas.width);
        dg_writer_u16(&writer, message->canvas.height);
        dg_writer_u64(&writer, message->canvas.revision);
        size_t cell_count = (size_t)message->canvas.width * message->canvas.height;
        for (size_t i = 0u; i < cell_count; ++i) {
            dg_writer_u8(&writer, (uint8_t)message->canvas.cells[i].glyph);
            dg_writer_u8(&writer, message->canvas.cells[i].color);
        }
    }

    dg_writer_u8(&writer, message->has_priming_submission ? 1u : 0u);
    if (message->has_priming_submission) {
        dg_encode_submission_view(&writer, &message->priming_submission);
    }

    dg_writer_u8(&writer, message->thread_count);
    for (uint8_t t = 0u; t < message->thread_count; ++t) {
        const DgThreadView *thread = &message->threads[t];
        dg_writer_u8(&writer, thread->submission_count);
        for (uint8_t s = 0u; s < thread->submission_count; ++s) {
            dg_encode_submission_view(&writer, &thread->submissions[s]);
        }
    }

    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_room_snapshot(
    DgRoomSnapshot *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    DgRoomSnapshot decoded;
    memset(&decoded, 0, sizeof(decoded));
    DgReader reader = {input, length, 0u, true};
    decoded.room_id = dg_reader_u64(&reader);
    dg_reader_string(&reader, decoded.room_name, sizeof(decoded.room_name));
    dg_reader_string(&reader, decoded.code, sizeof(decoded.code));
    uint8_t mode = dg_reader_u8(&reader);
    uint8_t phase = dg_reader_u8(&reader);
    if (mode > DG_ROOM_MODE_GUESS || phase > DG_ROOM_CLOSING) {
        reader.valid = false;
    }
    decoded.mode = (DgRoomMode)mode;
    decoded.phase = (DgRoomPhase)phase;
    decoded.room_seq = dg_reader_u64(&reader);
    decoded.round = dg_reader_u32(&reader);
    decoded.total_rounds = dg_reader_u32(&reader);
    decoded.self_participant_id = dg_reader_u64(&reader);
    decoded.owner_participant_id = dg_reader_u64(&reader);
    decoded.drawer_participant_id = dg_reader_u64(&reader);
    decoded.participant_count = dg_reader_u8(&reader);
    if (decoded.participant_count > DG_ROOM_PLAYER_MAX) {
        reader.valid = false;
    }
    for (uint8_t i = 0u; reader.valid && i < decoded.participant_count; ++i) {
        DgParticipantView *participant = &decoded.participants[i];
        participant->participant_id = dg_reader_u64(&reader);
        participant->account_id = dg_reader_u64(&reader);
        dg_reader_string(&reader, participant->display_name, sizeof(participant->display_name));
        participant->score = dg_reader_u32(&reader);
        uint8_t connected = dg_reader_u8(&reader);
        if (connected > 1u) reader.valid = false;
        participant->connected = connected != 0u;
    }

    uint8_t has_canvas = dg_reader_u8(&reader);
    if (has_canvas > 1u) reader.valid = false;
    if (reader.valid && has_canvas != 0u) {
        uint16_t width = dg_reader_u16(&reader);
        uint16_t height = dg_reader_u16(&reader);
        uint64_t revision = dg_reader_u64(&reader);
        size_t cell_count = (size_t)width * height;
        if (!reader.valid || width == 0u || height == 0u ||
            cell_count > (reader.length - reader.position) / 2u ||
            dg_canvas_init(&decoded.canvas, width, height) != TG_OK) {
            reader.valid = false;
        }
        for (size_t i = 0u; reader.valid && i < cell_count; ++i) {
            decoded.canvas.cells[i].glyph = (char)dg_reader_u8(&reader);
            decoded.canvas.cells[i].color = dg_reader_u8(&reader);
        }
        if (reader.valid) {
            decoded.canvas.revision = revision;
        }
    }

    uint8_t has_priming = dg_reader_u8(&reader);
    if (has_priming > 1u) reader.valid = false;
    if (reader.valid && has_priming != 0u) {
        decoded.has_priming_submission = true;
        dg_decode_submission_view(&reader, &decoded.priming_submission);
    }

    decoded.thread_count = dg_reader_u8(&reader);
    if (decoded.thread_count > DG_ROOM_PLAYER_MAX) {
        reader.valid = false;
    }
    for (uint8_t t = 0u; reader.valid && t < decoded.thread_count; ++t) {
        DgThreadView *thread = &decoded.threads[t];
        thread->submission_count = dg_reader_u8(&reader);
        if (thread->submission_count > DG_ROOM_PLAYER_MAX) {
            reader.valid = false;
            break;
        }
        for (uint8_t s = 0u; reader.valid && s < thread->submission_count; ++s) {
            dg_decode_submission_view(&reader, &thread->submissions[s]);
        }
    }

    if (dg_reader_result(&reader) != TG_OK) {
        dg_room_snapshot_destroy(&decoded);
        return TG_ERR_INVALID;
    }
    *message = decoded;
    return TG_OK;
}

TgResult dg_protocol_encode_room_delta(
    uint8_t *output, size_t capacity, size_t *length, const DgRoomDelta *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u64(&writer, message->room_id);
    dg_writer_u64(&writer, message->room_seq);
    dg_writer_u8(&writer, (uint8_t)message->phase);
    dg_writer_u32(&writer, message->round);
    dg_writer_u64(&writer, message->owner_participant_id);
    dg_writer_u64(&writer, message->drawer_participant_id);
    dg_writer_u64(&writer, message->canvas_revision);
    dg_writer_u64(&writer, message->participant_id);
    uint8_t flags = (message->clear_canvas ? 1u : 0u) |
        (message->has_draw ? 2u : 0u) |
        (message->has_connection_change ? 4u : 0u) |
        (message->participant_connected ? 8u : 0u) |
        (message->participant_removed ? 16u : 0u);
    dg_writer_u8(&writer, flags);
    dg_writer_string(&writer, message->description, sizeof(message->description));
    dg_writer_string(&writer, message->participant_display_name, sizeof(message->participant_display_name));
    if (message->has_draw) dg_encode_operation(&writer, &message->draw);
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_room_delta(
    DgRoomDelta *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->room_id = dg_reader_u64(&reader);
    message->room_seq = dg_reader_u64(&reader);
    message->phase = (DgRoomPhase)dg_reader_u8(&reader);
    message->round = dg_reader_u32(&reader);
    message->owner_participant_id = dg_reader_u64(&reader);
    message->drawer_participant_id = dg_reader_u64(&reader);
    message->canvas_revision = dg_reader_u64(&reader);
    message->participant_id = dg_reader_u64(&reader);
    uint8_t flags = dg_reader_u8(&reader);
    if (message->phase > DG_ROOM_CLOSING || (flags & 0xe0u) != 0u) reader.valid = false;
    message->clear_canvas = (flags & 1u) != 0u;
    message->has_draw = (flags & 2u) != 0u;
    message->has_connection_change = (flags & 4u) != 0u;
    message->participant_connected = (flags & 8u) != 0u;
    message->participant_removed = (flags & 16u) != 0u;
    dg_reader_string(&reader, message->description, sizeof(message->description));
    dg_reader_string(&reader, message->participant_display_name, sizeof(message->participant_display_name));
    if (message->has_draw) dg_decode_operation(&reader, &message->draw);
    return dg_reader_result(&reader);
}

TgResult dg_protocol_encode_error(
    uint8_t *output, size_t capacity, size_t *length, const DgErrorResponse *message
)
{
    if (output == NULL || message == NULL) return TG_ERR_INVALID;
    DgWriter writer = {output, capacity, 0u, true};
    dg_writer_u32(&writer, (uint32_t)message->code);
    dg_writer_u64(&writer, message->authoritative_revision);
    dg_writer_string(&writer, message->message, sizeof(message->message));
    return dg_writer_result(&writer, length);
}

TgResult dg_protocol_decode_error(
    DgErrorResponse *message, const uint8_t *input, size_t length
)
{
    if (message == NULL || input == NULL) return TG_ERR_INVALID;
    memset(message, 0, sizeof(*message));
    DgReader reader = {input, length, 0u, true};
    message->code = (DgProtocolErrorCode)dg_reader_u32(&reader);
    message->authoritative_revision = dg_reader_u64(&reader);
    dg_reader_string(&reader, message->message, sizeof(message->message));
    if (message->code < DG_PROTOCOL_ERROR_BAD_MESSAGE || message->code > DG_PROTOCOL_ERROR_INTERNAL) {
        reader.valid = false;
    }
    return dg_reader_result(&reader);
}
