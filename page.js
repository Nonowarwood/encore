const still = matchMedia("(prefers-reduced-motion: reduce)").matches || navigator.connection?.saveData;
document.documentElement.classList.add("js");

// The player at the top: a picture first, then the same thing moving.
const hero = document.querySelector("[data-hero]");
if (hero && !still) {
  const v = Object.assign(document.createElement("video"), { muted: true, loop: true, playsInline: true, src: `${hero.dataset.hero}${matchMedia("(max-width: 820px)").matches ? "-small" : ""}.mp4` });
  v.setAttribute("aria-hidden", "true"); v.addEventListener("playing", () => v.classList.add("on"), { once: true }); hero.append(v);
  new IntersectionObserver(([e]) => e.isIntersecting ? v.play().catch(() => {}) : v.pause()).observe(hero);
}

// The trailer: nothing is asked of YouTube before you press play.
const film = document.querySelector(".film button");
if (film) film.onclick = () => {
  const { youtube, file, title } = film.dataset;
  const e = youtube ? Object.assign(document.createElement("iframe"), { src: `https://www.youtube-nocookie.com/embed/${youtube}?autoplay=1&rel=0`, allow: "autoplay; encrypted-media; picture-in-picture; fullscreen", allowFullscreen: true, title }) : Object.assign(document.createElement("video"), { src: file, controls: true, autoplay: true, playsInline: true });
  film.replaceWith(e); e.focus();
};

// The features, sung one after the other. Two videos take turns, so the screen never goes black between them.
const song = document.querySelector("#song");
if (song) {
  const lines = [...song.querySelectorAll(".lines button")], notes = [...song.querySelectorAll(".notes p")], fill = song.querySelector(".bar b"), toggle = song.querySelector("#toggle"), glass = song.querySelector(".glass");
  const pair = [0, 1].map(() => { const v = Object.assign(document.createElement("video"), { muted: true, playsInline: true, preload: "none" }); v.setAttribute("aria-hidden", "true"); glass.append(v); return v; });
  const clip = i => `${song.dataset.clips}${lines[i].dataset.clip}.mp4`;
  let now = -1, front = pair[0], wants = !still, seen = false;
  const label = () => { song.classList.toggle("playing", wants); toggle.setAttribute("aria-label", wants ? song.dataset.pause : song.dataset.play); };
  const load = (v, i) => { if (v.dataset.i !== String(i)) { v.dataset.i = i; v.src = clip(i); } v.preload = "auto"; };
  function show(i) {
    now = i; const v = pair.find(v => v !== front) ?? pair[1], old = front;
    lines.forEach((b, k) => k === i ? b.setAttribute("aria-current", "true") : b.removeAttribute("aria-current")); notes.forEach((p, k) => p.classList.toggle("on", k === i));
    front = v; load(v, i); if (v.currentTime) v.currentTime = 0;
    const swap = () => { if (front !== v) return; v.classList.add("on"); old.classList.remove("on"); old.pause(); load(old, (i + 1) % lines.length); };
    v.readyState >= 2 ? swap() : v.addEventListener("canplay", swap, { once: true });     // (canplay comes again after a rewind, loadeddata does not)
    if (wants && seen) v.play().catch(() => { wants = false; label(); });
  }
  for (const v of pair) v.addEventListener("ended", () => { if (v === front && wants) show((now + 1) % lines.length); });
  lines.forEach((b, i) => b.onclick = () => { wants = true; label(); show(i); });
  toggle.onclick = () => { wants = !wants; label(); if (!wants) front.pause(); else if (now < 0) show(0); else front.play().catch(() => {}); };
  (function tick() { if (seen) fill.style.transform = `scaleX(${front.duration ? front.currentTime / front.duration : 0})`; requestAnimationFrame(tick); })();
  lines[0].setAttribute("aria-current", "true"); notes[0].classList.add("on"); label();
  new IntersectionObserver(([e]) => { seen = e.isIntersecting; if (!seen) front.pause(); else if (wants) now < 0 ? show(0) : front.play().catch(() => {}); }, { threshold: .35 }).observe(glass);
}
