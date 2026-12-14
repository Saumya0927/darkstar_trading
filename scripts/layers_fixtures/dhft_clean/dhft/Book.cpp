int best_bid(const int* prices, int n) { int best = 0; for (int i = 0; i < n; ++i) { if (prices[i] > best) { best = prices[i]; } } return best; }
