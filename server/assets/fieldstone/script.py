# Alternate finish: Darker river stone.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
