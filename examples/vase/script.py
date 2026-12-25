# This decoration has no click action. Building tools keep their usual behavior.
def interact(event):
    if event["input"] == "use":
        return "deny"
    return "default"
