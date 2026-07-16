#include <assert.h>
#include <string.h>

#include <draw_room/room.h>

int main(void)
{
    DgRoomRules rules;
    memset(&rules, 0, sizeof(rules));
    rules.canvas_width = 8u;
    rules.canvas_height = 4u;
    rules.min_players = 1u;
    rules.max_players = 4u;
    strcpy(rules.allowed_glyphs, " #.");
    strcpy(rules.prompt, "cat");

    DgRoom room;
    assert(dg_room_init(&room, 1u, "room test", &rules) == TG_OK);
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_PLAYER_JOIN;
    event.data.join.account_id = 10u;
    strcpy(event.data.join.display_name, "owner");
    DgRoomEffectList effects;
    assert(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    uint64_t owner = effects.items[0].participant_id;

    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_PLAYER_READY;
    event.participant_id = owner;
    event.data.ready = true;
    assert(dg_room_apply_event(&room, &event, &effects) == TG_OK);

    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_START_REQUEST;
    event.participant_id = owner;
    assert(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    assert(room.phase == DG_ROOM_DRAWING);

    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_DRAW_OPERATION;
    event.participant_id = owner;
    event.data.draw.expected_canvas_revision = room.canvas.revision;
    event.data.draw.patch_count = 1u;
    event.data.draw.patches[0] = (DgDrawPatch){0u, 0u, {'#', 1u}};
    assert(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    assert(effects.items[0].has_draw);

    dg_room_destroy(&room);
    return 0;
}
