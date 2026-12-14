export class VelaFieldParent extends JSWindowActorParent {
  receiveMessage({name, data}) {
    if (name !== "VelaField:Mode" ||
        !["off", "text", "protected"].includes(data)) return;
    const context = this.browsingContext;
    if (!context || context.currentWindowGlobal !== this.manager ||
        this.manager.documentURI?.scheme !== "https") return;
    const host = context.top?.embedderElement;
    if (host) Services.obs.notifyObservers(host, "vela-browser-field", data);
  }
}
