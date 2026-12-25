# Alternate finish: Clean bronze.
def interact(event):
    if event["input"] == "use":
        return "finish"
    return "default"
