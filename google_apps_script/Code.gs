/**
 * JK BMS -> Google Sheets logger.
 *
 * Setup:
 *  1. Create a Google Sheet, then Extensions > Apps Script.
 *  2. Replace the editor contents with this file and save.
 *  3. Optionally set TOKEN below (and the same value in GSHEET_TOKEN in secrets.h).
 *  4. Deploy > New deployment > type "Web app":
 *       Execute as: Me      Who has access: Anyone
 *  5. Copy the Web app URL (ends in /exec) into GSHEET_SCRIPT_URL in secrets.h.
 *  After editing this script, use Deploy > Manage deployments > Edit > New version
 *  so the same URL serves the new code.
 */

const TOKEN = '';           // shared secret, '' = no check
const SHEET_NAME = 'Data';

const COLUMNS = [
  ['Timestamp', null],
  ['Reason', 'reason'],
  ['Voltage (V)', 'voltage'],
  ['Current (A)', 'current'],
  ['Power (W)', 'power'],
  ['SOC (%)', 'soc'],
  ['SOH (%)', 'soh'],
  ['Remaining (Ah)', 'remain_ah'],
  ['Nominal (Ah)', 'nominal_ah'],
  ['Cycles', 'cycles'],
  ['Cycle total (Ah)', 'cycle_ah'],
  ['T1 (C)', 'temp1'],
  ['T2 (C)', 'temp2'],
  ['MOS (C)', 'mos_temp'],
  ['Charge MOS', 'charging'],
  ['Discharge MOS', 'discharging'],
  ['Balancing', 'balancing'],
  ['Balance current (A)', 'balance_current'],
  ['Alarms', 'alarms'],
  ['Avg cell (V)', 'avg_cell'],
  ['Delta cell (V)', 'delta_cell'],
  ['Min cell #', 'min_cell'],
  ['Max cell #', 'max_cell'],
  ['BMS runtime (s)', 'runtime_s'],
];

function doPost(e) {
  try {
    const d = JSON.parse(e.postData.contents);
    if (TOKEN && d.token !== TOKEN) return reply({ error: 'bad token' });

    const lock = LockService.getScriptLock();
    lock.waitLock(10000);
    try {
      const ss = SpreadsheetApp.getActiveSpreadsheet();
      const sheet = ss.getSheetByName(SHEET_NAME) || ss.insertSheet(SHEET_NAME);
      const cells = Array.isArray(d.cells) ? d.cells : [];

      // Sheets created before the Reason column existed: insert it as column B so old rows stay aligned
      if (sheet.getLastRow() > 0 && sheet.getRange(1, 2).getValue() !== 'Reason') {
        sheet.insertColumnAfter(1);
        sheet.getRange(1, 2).setValue('Reason');
      }

      // Header row: fixed columns + one column per cell (grows if more cells appear)
      const width = COLUMNS.length + cells.length;
      if (sheet.getLastRow() === 0 || sheet.getLastColumn() < width) {
        const header = COLUMNS.map(c => c[0]);
        for (let i = 1; i <= cells.length; i++) header.push('Cell ' + i + ' (V)');
        sheet.getRange(1, 1, 1, header.length).setValues([header]).setFontWeight('bold');
        sheet.setFrozenRows(1);
      }

      const row = COLUMNS.map(c => (c[1] === null ? new Date() : d[c[1]]));
      sheet.appendRow(row.concat(cells));
    } finally {
      lock.releaseLock();
    }
    return reply({ status: 'ok' });
  } catch (err) {
    return reply({ error: String(err) });
  }
}

function doGet() {
  return reply({ status: 'ok', info: 'JK BMS logger is running - POST data to this URL' });
}

function reply(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj)).setMimeType(ContentService.MimeType.JSON);
}
