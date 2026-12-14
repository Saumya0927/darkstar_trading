struct Shape { virtual ~Shape() = default; virtual int sides() const = 0; };
struct Square final : Shape { int sides() const override { return 4; } };
int count() { Square s; const Shape& r = s; return r.sides(); }
Shape* make() { return new Square; }
