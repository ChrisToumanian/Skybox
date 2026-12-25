# Alternate finish: Green slate.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
