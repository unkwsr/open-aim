(() => {
  const status = window.aimDesktop?.mouseAcceleration?.status;
  if (status !== "off" || window.__aimRawInputNotice) return;
  window.__aimRawInputNotice = true;

  const hideNotice = () => {
    for (const notice of document.querySelectorAll(".al-raw-input-notice")) {
      notice.hidden = true;
      notice.setAttribute("aria-hidden", "true");
      notice.style.setProperty("display", "none", "important");
    }
  };

  const observer = new MutationObserver(hideNotice);
  const syncObserver = () => {
    if (document.pointerLockElement) observer.disconnect();
    else {
      hideNotice();
      observer.observe(document.documentElement, { childList: true, subtree: true });
    }
  };
  document.addEventListener("pointerlockchange", syncObserver);
  document.addEventListener("visibilitychange", syncObserver);
  syncObserver();
})();
