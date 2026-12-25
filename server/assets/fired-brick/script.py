# Alternate finish: Carbon-fired brick.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
