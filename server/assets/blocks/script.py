# Pack rules are evaluated on the server after the placement checks.
def interact(event):
    if event["input"] == "left":
        return "place"
    if event["input"] == "right":
        return "remove"
    if event["input"] == "use":
        return "finish"
    if event["input"] == "move":
        return "move"
    return "deny"
