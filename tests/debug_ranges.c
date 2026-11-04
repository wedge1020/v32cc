/* tests/debuginfo.py: three functions (parameters, nested block scopes, a float one, main); with -g the variables of each
 * must end before the next function starts (docs/DEBUG.md, ";@src -" after every function). */
int g;
int work(int a, int b)
{
    int c = a + b;
    {
        int d = c * 2;
        g = d;
        {
            int e = d + 1;
            g += e;
        }
    }
    return c;
}
float half(float x)
{
    float y = x * 0.5f;
    return y;
}
int main(void)
{
    int r = work(1, 2);
    float h = half(3.0f);
    return r + (int)h;
}
