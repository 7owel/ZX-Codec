import {call} from './studio-client.js';

let opening;

export function tileStudy() {
  opening ??= call('lab-open').catch(error => {
    opening = undefined;
    throw error;
  });
  return opening;
}

export function readView(viewport) {
  return call('lab-view', {viewport});
}

export async function readPatch(col, row) {
  await tileStudy();
  return call('lab-patch', {col,row});
}
