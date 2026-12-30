/* The only place that talks to C++. */
import { getNativeFunction } from './juce/index.js';

const api = getNativeFunction('api');
window.backend = (method, params = {}) => api(method, params);
window.__JUCE__.backend.addEventListener('menu', command => window.onMenu(command));
window.startApp();
