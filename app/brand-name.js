// Lobby branding and window title.
(() => {
  if (window.__aimBrandName) return;
  window.__aimBrandName = true;
  const NAME = "openVaim";

  function fix() {
    if (/open-aim/i.test(document.title)) document.title = document.title.replace(/open-aim/gi, NAME);
    const brand = document.querySelector(".hall-topnav .hall-brand");
    if (!brand || brand.querySelector(".hall-brand-logo")) return;

    // vc-ui: the brand is the VALORANT client's PLAY block: the coral mark and the wordmark set in the display
    // face on a paper slab (vc-ui/shell.css). It keeps the logo's class, so the theme still hides the game's own brand.
    if (document.documentElement.hasAttribute("data-vc-native")) {
      const mark = document.createElement("span");
      mark.className = "hall-brand-logo vc-brand";
      mark.setAttribute("role", "img");
      mark.setAttribute("aria-label", NAME);
      mark.innerHTML = '<i class="vc-brand-mark" aria-hidden="true"></i><b aria-hidden="true">open<em>Vaim</em></b>';
      brand.append(mark);
      brand.classList.add("es-has-logo");
      return;
    }
    const logo = new Image();
    logo.className = "hall-brand-logo";
    logo.alt = "openVaim";
    logo.onload = () => {
      if (!brand.querySelector(".hall-brand-logo")) { brand.append(logo); brand.classList.add("es-has-logo"); }
    };
    logo.src = "/local/openvaim-logo.png"; // openVaim wordmark (14 Nov 2026); old: open-aim-trainer-logo.png
  }

  fix();
  const title = document.querySelector("head > title");
  if (title) new MutationObserver(fix).observe(title, { childList: true, characterData: true, subtree: true });
  setInterval(fix, 1000);
})();
