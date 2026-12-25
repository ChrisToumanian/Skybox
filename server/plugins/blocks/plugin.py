"""Called on the server for each targeted action. Edit and save to reload."""
import time

last_use = {}


def interact(event, config):
    now = time.monotonic()
    player = event["player"]
    if now - last_use.get(player, float("-inf")) < config["cooldown_ms"] / 1000:
        return "deny"
    last_use[player] = now
    if event["input"] == "left" and event["can_place"]:
        if event["count"] < config["max_blocks"]:
            return "place"
    if event["target"]:
        if event["input"] == "move" and config["allow_remove"] and event["can_place"]:
            return "move"
        if event["input"] == "right" and config["allow_remove"]:
            return "remove"
        if event["input"] == "use" and config["allow_finish"]:
            return "finish"
    return "deny"


def pier():
    """Small editable structure, in grid cells relative to the shoreline."""
    stone, timber, lamp, pot, tile = 2, 4, 6, 8, 10
    for row in range(14):
        width = 2 if row >= 10 else 1
        for x in range(-width, width + 1):
            floor = timber
            if row in (0, 13) or abs(x) == 2:
                floor = stone
            elif row in (1, 12):
                floor = tile
            yield x, 0, -row, floor
            if row in (2, 8, 13) and abs(x) == width:
                yield x, 1, -row, lamp
            if row in (2, 5, 8, 10, 13) and abs(x) == width:
                yield x, -1, -row, timber + 1
    for x in (-2, 2):
        yield x, 1, -10, pot + int(x > 0)
