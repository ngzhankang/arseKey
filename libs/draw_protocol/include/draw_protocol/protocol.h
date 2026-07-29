#ifndef DRAW_PROTOCOL_PROTOCOL_H
#define DRAW_PROTOCOL_PROTOCOL_H

#include <tg/base.h>

#include <draw_protocol/model.h>

#define DG_PROTOCOL_MAGIC 0x4153474du
#define DG_PROTOCOL_VERSION 1u
#define DG_PROTOCOL_HEADER_SIZE 20u
#define DG_PROTOCOL_PAYLOAD_MAX (64u * 1024u)

typedef enum DgMessageType {
    DG_MSG_C_HELLO = 1,
    DG_MSG_S_HELLO,
    DG_MSG_C_LOGIN,
    DG_MSG_S_LOGIN_RESULT,
    DG_MSG_C_LIST_ROOMS,
    DG_MSG_S_ROOM_LIST,
    DG_MSG_C_CREATE_ROOM,
    DG_MSG_S_CREATE_ROOM_RESULT,
    DG_MSG_C_JOIN_ROOM,
    DG_MSG_S_JOIN_ROOM_RESULT,
    DG_MSG_S_ROOM_SNAPSHOT,
    DG_MSG_S_ROOM_EVENT,
    DG_MSG_C_START_GAME,
    DG_MSG_C_DRAW_OPERATION,
    DG_MSG_S_DRAW_ACCEPTED,
    DG_MSG_S_DRAW_REJECTED,
    DG_MSG_C_SUBMIT_GUESS,
    DG_MSG_S_GUESS_RESULT,
    DG_MSG_C_RESUME_ROOM,
    DG_MSG_S_RESUME_ROOM_RESULT,
    DG_MSG_S_ERROR,
    DG_MSG_C_SUBMIT_PROMPT,
    DG_MSG_C_SUBMIT_DRAWING
} DgMessageType;

typedef struct DgProtocolHeader {
    uint32_t magic;
    uint16_t protocol_version;
    uint16_t message_type;
    uint32_t payload_length;
    uint64_t request_id;
} DgProtocolHeader;

typedef struct DgHelloRequest {
    char display_name[32];
} DgHelloRequest;

typedef struct DgHelloResponse {
    uint64_t connection_id;
    uint64_t account_id;
} DgHelloResponse;

typedef struct DgCreateRoomRequest {
    char room_name[64];
    uint32_t min_players;
    uint32_t max_players;
    bool is_public;
    DgRoomMode mode;
    bool is_monochrome;
    uint32_t max_drawing_submit_seconds;
    uint32_t max_prompt_submit_seconds;
    /* guess-mode-only fields, ignored when mode == DG_ROOM_MODE_RELAY */
    uint16_t canvas_width;
    uint16_t canvas_height;
    char allowed_glyphs[64];
    char prompt[64];
} DgCreateRoomRequest;

typedef struct DgRoomCommandRequest {
    uint64_t room_id;
} DgRoomCommandRequest;

typedef struct DgDrawRequest {
    uint64_t room_id;
    DgDrawOperation operation;
} DgDrawRequest;

typedef struct DgGuessRequest {
    uint64_t room_id;
    char guess[64];
} DgGuessRequest;

typedef struct DgSubmitPromptRequest {
    uint64_t room_id;
    char text[128];
} DgSubmitPromptRequest;

typedef struct DgSubmitDrawingRequest {
    uint64_t room_id;
    DgDrawOperation operation;
} DgSubmitDrawingRequest;

typedef enum DgProtocolErrorCode {
    DG_PROTOCOL_ERROR_BAD_MESSAGE = 1,
    DG_PROTOCOL_ERROR_BAD_PHASE,
    DG_PROTOCOL_ERROR_NOT_FOUND,
    DG_PROTOCOL_ERROR_FORBIDDEN,
    DG_PROTOCOL_ERROR_CONFLICT,
    DG_PROTOCOL_ERROR_CAPACITY,
    DG_PROTOCOL_ERROR_INTERNAL
} DgProtocolErrorCode;

typedef struct DgErrorResponse {
    DgProtocolErrorCode code;
    uint64_t authoritative_revision;
    char message[96];
} DgErrorResponse;

TgResult dg_protocol_encode_header(
    uint8_t output[DG_PROTOCOL_HEADER_SIZE],
    const DgProtocolHeader *header
);
TgResult dg_protocol_decode_header(
    DgProtocolHeader *header,
    const uint8_t input[DG_PROTOCOL_HEADER_SIZE]
);
bool dg_protocol_header_valid(const DgProtocolHeader *header);

TgResult dg_protocol_encode_frame(
    uint8_t *output,
    size_t output_capacity,
    size_t *output_length,
    DgMessageType message_type,
    uint64_t request_id,
    const uint8_t *payload,
    size_t payload_length
);
TgResult dg_protocol_peek_frame(
    const uint8_t *input,
    size_t input_length,
    DgProtocolHeader *header,
    size_t *frame_length
);

TgResult dg_protocol_encode_hello_request(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgHelloRequest *message
);
TgResult dg_protocol_decode_hello_request(
    DgHelloRequest *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_hello_response(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgHelloResponse *message
);
TgResult dg_protocol_decode_hello_response(
    DgHelloResponse *message,
    const uint8_t *input,
    size_t length
);

TgResult dg_protocol_encode_create_room(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgCreateRoomRequest *message
);
TgResult dg_protocol_decode_create_room(
    DgCreateRoomRequest *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_room_command(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgRoomCommandRequest *message
);
TgResult dg_protocol_decode_room_command(
    DgRoomCommandRequest *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_draw(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgDrawRequest *message
);
TgResult dg_protocol_decode_draw(
    DgDrawRequest *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_guess(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgGuessRequest *message
);
TgResult dg_protocol_decode_guess(
    DgGuessRequest *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_submit_prompt(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgSubmitPromptRequest *message
);
TgResult dg_protocol_decode_submit_prompt(
    DgSubmitPromptRequest *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_submit_drawing(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgSubmitDrawingRequest *message
);
TgResult dg_protocol_decode_submit_drawing(
    DgSubmitDrawingRequest *message,
    const uint8_t *input,
    size_t length
);

TgResult dg_protocol_encode_room_snapshot(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgRoomSnapshot *message
);
TgResult dg_protocol_decode_room_snapshot(
    DgRoomSnapshot *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_room_delta(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgRoomDelta *message
);
TgResult dg_protocol_decode_room_delta(
    DgRoomDelta *message,
    const uint8_t *input,
    size_t length
);
TgResult dg_protocol_encode_error(
    uint8_t *output,
    size_t capacity,
    size_t *length,
    const DgErrorResponse *message
);
TgResult dg_protocol_decode_error(
    DgErrorResponse *message,
    const uint8_t *input,
    size_t length
);

#endif
