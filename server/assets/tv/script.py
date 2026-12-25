# The shared finish bit powers the screen, nearby light and receiver noise.
def interact(event):
    if event["input"] == "use":
        return "toggle_glow"
    return "default"
