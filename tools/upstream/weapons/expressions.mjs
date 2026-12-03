// A small reader for the data-only expressions in upstream's minified bundles.
//
// The upstream bundles are small enough to parse by hand: numbers, strings, booleans, null,
// arrays, plain objects, member access, unary minus and the four arithmetic operators cover
// every weapon table. Nothing is executed, so a bundle change cannot run code here. Anything
// outside the subset throws, and the caller reports the anchor as unreadable.

export class ExpressionError extends Error {}

const numberStart = /[0-9.]/;

export function parseExpression(source, start, resolveIdentifier, onKey) {
  const reader = new Reader(source, start, resolveIdentifier, onKey);
  const value = reader.expression();
  reader.ws();
  return { value, end: reader.pos };
}

class Reader {
  constructor(source, pos, resolveIdentifier, onKey) {
    this.source = source;
    this.pos = pos;
    this.resolveIdentifier = resolveIdentifier ?? null;
    this.onKey = onKey ?? null;
    this.depth = 0;
  }

  fail(message) {
    const line = this.source.slice(0, this.pos).split('\n').length;
    throw new ExpressionError(`${message} (line ${line})`);
  }

  ws() {
    for (;;) {
      const c = this.source[this.pos];
      if (c === ' ' || c === '\t' || c === '\n' || c === '\r') {
        this.pos += 1;
      } else if (c === '/' && this.source[this.pos + 1] === '/') {
        while (this.pos < this.source.length && this.source[this.pos] !== '\n') this.pos += 1;
      } else if (c === '/' && this.source[this.pos + 1] === '*') {
        const end = this.source.indexOf('*/', this.pos + 2);
        if (end < 0) this.fail('unterminated comment');
        this.pos = end + 2;
      } else {
        return;
      }
    }
  }

  take(text) {
    this.ws();
    if (!this.source.startsWith(text, this.pos)) this.fail(`expected ${text}`);
    this.pos += text.length;
  }

  peek(text) {
    this.ws();
    return this.source.startsWith(text, this.pos);
  }

  expression() {
    let value = this.term();
    for (;;) {
      this.ws();
      const c = this.source[this.pos];
      if (c !== '+' && c !== '-') return value;
      this.pos += 1;
      const right = this.term();
      if (typeof value !== 'number' || typeof right !== 'number') this.fail('arithmetic on non-number');
      value = c === '+' ? value + right : value - right;
    }
  }

  term() {
    let value = this.unary();
    for (;;) {
      this.ws();
      const c = this.source[this.pos];
      if (c !== '*' && c !== '/') return value;
      this.pos += 1;
      const right = this.unary();
      if (typeof value !== 'number' || typeof right !== 'number') this.fail('arithmetic on non-number');
      value = c === '*' ? value * right : value / right;
    }
  }

  unary() {
    this.ws();
    const c = this.source[this.pos];
    if (c === '-') {
      this.pos += 1;
      const value = this.unary();
      if (typeof value !== 'number') this.fail('minus on non-number');
      return -value;
    }
    if (c === '+') {
      this.pos += 1;
      return this.unary();
    }
    if (c === '!') {
      this.pos += 1;
      return !this.unary();
    }
    return this.postfix();
  }

  postfix() {
    let value = this.primary();
    for (;;) {
      this.ws();
      if (this.source[this.pos] === '.') {
        this.pos += 1;
        const name = this.identifier();
        if (this.peek('(')) {
          value = this.call(value, name);
        } else {
          if (value === null || typeof value !== 'object') this.fail(`member ${name} of non-object`);
          if (!Object.hasOwn(value, name)) this.fail(`missing member ${name}`);
          value = value[name];
        }
      } else if (this.source[this.pos] === '[') {
        this.pos += 1;
        const index = this.expression();
        this.take(']');
        if (value === null || typeof value !== 'object') this.fail('index of non-object');
        if (!Object.hasOwn(value, index)) this.fail(`missing index ${index}`);
        value = value[index];
      } else {
        return value;
      }
    }
  }

  call(target, name) {
    this.take('(');
    const args = [];
    if (!this.peek(')')) {
      for (;;) {
        args.push(this.expression());
        if (this.peek(',')) {
          this.pos += 1;
          continue;
        }
        break;
      }
    }
    this.take(')');
    if (name === 'slice' && Array.isArray(target)) return target.slice(...args);
    this.fail(`unsupported call ${name}`);
  }

  primary() {
    this.ws();
    const c = this.source[this.pos];
    if (c === '{') return this.object();
    if (c === '[') return this.array();
    if (c === '(') {
      this.pos += 1;
      const value = this.expression();
      this.take(')');
      return value;
    }
    if (c === '"' || c === "'") return this.string(c);
    if (numberStart.test(c)) return this.number();
    const name = this.identifier();
    if (name === 'true') return true;
    if (name === 'false') return false;
    if (name === 'null') return null;
    if (name === 'undefined') return undefined;
    if (this.resolveIdentifier) return this.resolveIdentifier(name);
    this.fail(`unsupported identifier ${name}`);
  }

  object() {
    this.take('{');
    this.depth += 1;
    const out = {};
    for (;;) {
      this.ws();
      if (this.peek('}')) {
        this.pos += 1;
        this.depth -= 1;
        return out;
      }
      if (this.peek('...')) {
        this.pos += 3;
        const spread = this.expression();
        if (spread === null || typeof spread !== 'object' || Array.isArray(spread)) {
          this.fail('spread of non-object');
        }
        Object.assign(out, spread);
      } else {
        this.ws();
        const keyStart = this.pos;
        const key = this.key();
        this.take(':');
        const value = this.expression();
        out[key] = value;
        if (this.depth === 1 && this.onKey) this.onKey(key, keyStart, this.pos);
      }
      this.ws();
      if (this.peek(',')) {
        this.pos += 1;
        continue;
      }
      this.take('}');
      this.depth -= 1;
      return out;
    }
  }

  array() {
    this.take('[');
    const out = [];
    for (;;) {
      this.ws();
      if (this.peek(']')) {
        this.pos += 1;
        return out;
      }
      if (this.peek(',')) {
        this.pos += 1;
        out.push(undefined);
        continue;
      }
      out.push(this.expression());
      this.ws();
      if (this.peek(',')) {
        this.pos += 1;
        continue;
      }
      this.take(']');
      return out;
    }
  }

  key() {
    this.ws();
    const c = this.source[this.pos];
    if (c === '"' || c === "'") return this.string(c);
    if (numberStart.test(c)) return String(this.number());
    return this.identifier();
  }

  identifier() {
    this.ws();
    const match = /^[A-Za-z_$][A-Za-z0-9_$]*/.exec(this.source.slice(this.pos, this.pos + 256));
    if (!match) this.fail('expected identifier');
    this.pos += match[0].length;
    return match[0];
  }

  string(quote) {
    this.pos += 1;
    let out = '';
    for (;;) {
      const c = this.source[this.pos];
      if (c === undefined) this.fail('unterminated string');
      this.pos += 1;
      if (c === quote) return out;
      if (c !== '\\') {
        out += c;
        continue;
      }
      const esc = this.source[this.pos];
      this.pos += 1;
      if (esc === 'n') out += '\n';
      else if (esc === 't') out += '\t';
      else if (esc === 'r') out += '\r';
      else if (esc === 'u') {
        out += String.fromCharCode(parseInt(this.source.slice(this.pos, this.pos + 4), 16));
        this.pos += 4;
      } else if (esc === 'x') {
        out += String.fromCharCode(parseInt(this.source.slice(this.pos, this.pos + 2), 16));
        this.pos += 2;
      } else out += esc;
    }
  }

  number() {
    const match = /^(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?/.exec(this.source.slice(this.pos, this.pos + 64));
    if (!match) this.fail('malformed number');
    this.pos += match[0].length;
    return Number(match[0]);
  }
}
