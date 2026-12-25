# Alternate finish: Black lacquer.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
