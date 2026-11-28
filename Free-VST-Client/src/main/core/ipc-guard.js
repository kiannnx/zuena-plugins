'use strict';
// Quién puede llamar al proceso principal por IPC: solo el marco principal de la ventana del launcher,
// con la interfaz local (file:). La ventana no navega a ningún otro lado (will-navigate se cancela y no
// abre ventanas nuevas), así que esto identifica a la interfaz sin depender de cómo se escriba la ruta.
// Antes se comparaba el texto de la ruta: con nombres cortos de Windows (C:\Users\RUNNER~1\…) o con otra
// combinación de mayúsculas, Chromium usaba otra forma y el launcher se rechazaba a sí mismo (EB-52).

/**
 * @param {{ sender: object, senderFrame: object|null }} event  evento de ipcMain.handle
 * @param {object|null} win  la BrowserWindow del launcher
 */
function isTrustedSender(event, win) {
  if (!win || win.isDestroyed?.() || event?.sender !== win.webContents) return false;
  const frame = event.senderFrame;
  const main = win.webContents.mainFrame;
  if (!frame || !main || frame.processId !== main.processId || frame.routingId !== main.routingId) return false;
  try {
    return new URL(frame.url).protocol === 'file:';
  } catch {
    return false;
  }
}

module.exports = { isTrustedSender };
