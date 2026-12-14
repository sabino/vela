// Only report the input mode, never the field's contents, name or URL.
export class VelaFieldChild extends JSWindowActorChild {
  handleEvent(event) {
    if (!event.isTrusted) return;
    if (event.type === "pagehide" || event.type === "focusout") {
      if (this.open) this.sendAsyncMessage("VelaField:Mode", "off");
      this.open = false;
      return;
    }
    const target = event.composedTarget || event.target;
    if (event.type === "pointerdown") {
      this.tapped = Date.now();
      return;
    }
    // Keep script-driven autofocus from raising the keyboard on page load.
    if (event.type === "focusin" &&
        (!this.tapped || Date.now() - this.tapped > 1200)) return;
    if (!target || target.disabled || target.readOnly ||
        target.inputMode === "none") return;
    const type = target.type;
    if (!target.isContentEditable && target.localName !== "textarea" &&
        !(target.localName === "input" &&
          ["text","password","email","tel","search","url","number"].includes(type))) return;
    const hidden = type === "password" ||
      /(?:^|\s)(?:one-time-code|current-password|new-password|cc-number|cc-csc)(?:$|\s)/i
        .test(target.autocomplete || "");
    this.open = true;
    this.sendAsyncMessage("VelaField:Mode", hidden ? "protected" : "text");
  }
}
