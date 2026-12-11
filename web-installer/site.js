// The microsite's header, as in the web console: the light/dark switch (the browser's choice until one is
// picked here; kept in localStorage "theme") and the ☰ menu (closes on a link, outside, or Escape).
(() => {
  const root = document.documentElement, btn = document.getElementById("theme");
  const theme = () => root.dataset.theme || (matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light");
  const draw = () => { btn.textContent = theme() === "dark" ? "☀" : "☾"; };
  btn.addEventListener("click", () => {
    root.dataset.theme = theme() === "dark" ? "light" : "dark";
    try { localStorage.setItem("theme", root.dataset.theme); } catch (e) { /* private mode: this page only */ }
    draw();
  });
  draw();

  const ham = document.getElementById("ham"), menu = document.getElementById("menu");
  const show = (open) => {
    menu.hidden = !open;
    ham.textContent = open ? "✕" : "☰";
    ham.setAttribute("aria-expanded", String(open));
    if (open) menu.style.top = document.querySelector("header").getBoundingClientRect().bottom + "px";
  };
  ham.addEventListener("click", (e) => { e.stopPropagation(); show(menu.hidden); });
  menu.addEventListener("click", (e) => { if (e.target.closest("a")) show(false); });
  document.addEventListener("click", (e) => { if (!menu.hidden && !menu.contains(e.target)) show(false); });
  document.addEventListener("keydown", (e) => { if (e.key === "Escape" && !menu.hidden) { show(false); ham.focus(); } });
})();
