// Runs before the web app. What the app keeps about this performance in localStorage belongs to
// this instance of the plugin instead, and is saved in the DAW's project. The rest (presets,
// theme, language) is shared by all instances.
//
// /plugin/state.js, which the native window makes up, has set window.spaceminState to what the
// project holds: {} for a new instance.
(() => {
  const OWN = ["thereminen:settings:v1", "thereminen:apps:disabled", "thereminen:hum-song:v1"];
  const own = window.spaceminState ?? {};
  const { getItem, setItem, removeItem } = Storage.prototype;
  const isOwn = (storage, key) => storage === window.localStorage && OWN.includes(key);
  const save = () =>
    window.cefQuery?.({
      request: `state ${JSON.stringify(own)}`,
      persistent: false,
      onSuccess() {},
      onFailure() {},
    });

  Storage.prototype.getItem = function (key) {
    return isOwn(this, key) ? (own[key] ?? null) : getItem.call(this, key);
  };
  Storage.prototype.setItem = function (key, value) {
    if (!isOwn(this, key)) return setItem.call(this, key, value);
    if (own[key] === String(value)) return;
    own[key] = String(value);
    save();
  };
  Storage.prototype.removeItem = function (key) {
    if (!isOwn(this, key)) return removeItem.call(this, key);
    delete own[key];
    save();
  };

  // A plugin's window can't fill the screen: this hides the button for it.
  Object.defineProperty(document, "fullscreenEnabled", { get: () => false });
  // The offer to get the Android app.
  setItem.call(window.localStorage, "thereminen:appBannerDismissed:v1", "1");
})();
