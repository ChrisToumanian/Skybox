# The screen keeps playing when the light is switched off.
def interact(event):
    if event["input"] == "use":
        return "toggle_glow"
    return "default"
