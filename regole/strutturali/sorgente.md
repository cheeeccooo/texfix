- Indentazione: 4 spazi per livello (corpo dei riquadri, liste, righe di `align*`, `cases`, matrici).
- Mai `\\` a fine riga di testo: si va a capo con righe vuote, `\par`, `itemize` o formule in display. `\\` solo
  dentro `align*`, `gather*`, `cases`, matrici e tabelle.
- Un ambiente per riga: `\begin` e `\end` mai sulla riga del contenuto.
- Mai `\usepackage` né definizioni di preambolo in una lezione: un pacchetto che il documento non carica (`circuitikz`
  per un circuito, `booktabs` per `\toprule`) si chiede con una riga `% package: nome` dentro ciò che lo usa, e Texfix lo
  carica per tutto il documento.
- Le lettere accentate si scrivono come tali (à, è, ò, ù), anche quando la fonte è un `.tex` che le scrive alla maniera
  di TeX (`\`a`, `\'e`): il sorgente è in UTF-8.
