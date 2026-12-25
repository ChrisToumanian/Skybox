# Alternate finish: Bright brass.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
