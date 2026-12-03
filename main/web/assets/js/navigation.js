/* Independent screens share the shell, not a scrolling single-page menu. */
'use strict';
(() => {
  const pages = {
    overview: ['Overview', 'Your network at a glance.'],
    devices: ['Devices', 'Manage connected devices.'],
    network: ['Network', 'Connection details.'],
    settings: ['Settings', 'Wi-Fi and access controls.']
  };
  const drawer = document.getElementById('navigation-drawer');
  const toggle = document.getElementById('menu-toggle');
  function closeMenu() {
    if (drawer.open) drawer.close();
  }
  toggle.addEventListener('click', () => {
    drawer.showModal();
    toggle.setAttribute('aria-expanded', 'true');
    document.body.classList.add('menu-open');
  });
  document.getElementById('menu-close').addEventListener('click', closeMenu);
  drawer.addEventListener('close', () => {
    toggle.setAttribute('aria-expanded', 'false');
    document.body.classList.remove('menu-open');
    toggle.focus({preventScroll:true});
  });
  drawer.addEventListener('click', event => {
    if (event.target !== drawer) return;
    const bounds = drawer.getBoundingClientRect();
    if (event.clientX < bounds.left || event.clientX > bounds.right ||
        event.clientY < bounds.top || event.clientY > bounds.bottom) closeMenu();
  });
  // Close even when selecting the current screen (no hashchange in that case).
  document.querySelectorAll('[data-page]').forEach(link => link.addEventListener('click', closeMenu));
  drawer.querySelector('.brand').addEventListener('click', closeMenu);
  function navigate() {
    closeMenu();
    const requested = location.hash.replace(/^#\/?/, '');
    const page = pages[requested] ? requested : 'overview';
    document.querySelectorAll('[data-screen]').forEach(screen => { screen.hidden = screen.dataset.screen !== page; });
    document.querySelectorAll('[data-page]').forEach(link => {
      if (link.dataset.page === page) link.setAttribute('aria-current', 'page');
      else link.removeAttribute('aria-current');
    });
    document.getElementById('page-title').textContent = pages[page][0];
    document.getElementById('page-description').textContent = pages[page][1];
    document.title = `Relay | ${page[0].toUpperCase() + page.slice(1)}`;
    window.dispatchEvent(new CustomEvent('relay:navigate', {detail:page}));
    document.getElementById('page-title').focus({preventScroll:true});
    window.scrollTo({top:0, behavior:'instant'});
  }
  window.addEventListener('hashchange', navigate);
  navigate();
})();
