# One rule for this prop. The world still checks distance and build permissions.
def interact(event):
    if event["input"] == "use":
        return "deny"
    return "default"
