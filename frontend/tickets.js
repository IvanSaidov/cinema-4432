'use strict';

// Four quiet modules on every side. Encode just the opaque ticket ID.
function ticketCanvas(code) {
  qrcode.stringToBytes = text => Array.from(new TextEncoder().encode(text));
  const qr = qrcode(0, 'M');
  qr.addData(code, 'Byte');
  qr.make();
  const size = qr.getModuleCount();
  const scale = 8;
  const canvas = element('canvas', 'ticket-qr');
  canvas.width = canvas.height = (size + 8) * scale;
  canvas.role = 'img';
  canvas.setAttribute('aria-label', 'QR-код билета ' + code);
  const ctx = canvas.getContext('2d');
  ctx.fillStyle = '#fff';
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  ctx.fillStyle = '#000';
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      if (qr.isDark(y,x)) ctx.fillRect((x + 4) * scale, (y + 4) * scale, scale, scale);
    }
  }
  return canvas;
}

function appendTicketCode(stub, ticket) {
  try {
    const canvas = ticketCanvas(ticket.code);
    const save = link('Скачать QR-код', canvas.toDataURL('image/png'), 'download-qr');
    save.download = 'ticket-' + ticket.code.replace(/[^\w-]/g, '_') + '.png';
    stub.append(canvas, save);
  } catch {
    stub.append(element('p', 'warning', 'QR-код недоступен. Назовите код билета контролёру.'));
  }
  stub.append(element('small', 'muted', 'Код для входа'), element('code', '', ticket.code));
}

function decodeTicketImage(image) {
  const scale = Math.min(1, 1500 / Math.max(image.width, image.height));
  const canvas = element('canvas');
  canvas.width = Math.max(1, Math.round(image.width * scale));
  canvas.height = Math.max(1, Math.round(image.height * scale));
  const ctx = canvas.getContext('2d');
  ctx.drawImage(image, 0, 0, canvas.width, canvas.height);
  const pixels = ctx.getImageData(0, 0, canvas.width, canvas.height);
  return jsQR(pixels.data, pixels.width, pixels.height)?.data;
}

function uploadTicket(input, submit, result) {
  const label = element('label', 'qr-upload', 'Или выберите фото QR-кода');
  const file = element('input');
  file.type = 'file';
  file.accept = 'image/png,image/jpeg,image/webp';
  label.append(file);
  file.onchange = async () => {
    const source = file.files[0];
    if (!source || submit.disabled) return;
    file.value = input.value = '';
    input.disabled = submit.disabled = file.disabled = true;
    result.className = '';
    result.textContent = 'Считываем QR-код…';
    let bitmap;
    try {
      if (source.size > 10 * 1024 * 1024) throw new Error();
      bitmap = await createImageBitmap(source);
      const code = decodeTicketImage(bitmap);
      if (!code || code.length > input.maxLength || /[\x00-\x1F]/.test(code)) throw new Error();
      input.value = code;
      result.textContent = 'Код распознан. Нажмите «Проверить и погасить», чтобы зарегистрировать проход.';
    } catch {
      result.textContent = 'Не удалось прочитать QR-код. Выберите чёткое фото до 10 МБ или введите код вручную.';
    } finally {
      bitmap?.close();
      input.disabled = submit.disabled = file.disabled = false;
    }
  };
  return label;
}
