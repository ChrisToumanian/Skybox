def interact(event):
    if event["input"] == "use":
        return "toggle_glow"
    return "default"
