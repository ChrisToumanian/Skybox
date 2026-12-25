# Alternate finish: Rose sandstone.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
